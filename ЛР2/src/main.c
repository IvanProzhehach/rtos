/*
 * ЛР2: Thread Local Storage Pointers
 * Варіант 14 — Прожегач Іван
 *
 *   IDX = 14, Ntasks = 5, Mode = delay, Burst B = 4,
 *   TLS index V1/V2 = 0 / 1, Base = 110 мс
 *   Ni = 10 * Ntasks + IDX = 64 ітерації на задачу
 *   delay: vTaskDelay(pdMS_TO_TICKS(110 + 7*i))
 *
 * Уся інформація про стан задачі (TaskContext) та її профіль (Profile)
 * лежить у TLS-слотах самої задачі. Модулі нижче (checksum, burst-лог,
 * навантаження) не мають глобальних змінних: кожна функція бере потрібні
 * дані через xTaskGetThreadLocalStoragePointer(NULL, ...) — тобто з TLS
 * тієї задачі, яка її викликала. Тому вони thread-safe.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"

/* ---------------- Параметри варіанта 14 ---------------- */
#define VARIANT_IDX         14
#define N_TASKS             5
#define TLS_V1              0      /* слот для task_context_t */
#define TLS_V2              1      /* слот для profile_t      */
#define BURST_LINES         4      /* B: скільки рядків накопичувати перед друком */
#define BASE_DELAY_MS       110
#define BASE_CYCLES         0      /* режим busy не використовується */
#define STEP_DELAY_MS       7
#define STEP_CYCLES         800
#define N_ITER              ( 10 * N_TASKS + VARIANT_IDX )   /* = 64 */

/* ---------------- Структури з методички ---------------- */
#define BURST_N             5      /* ємність буфера; використовуємо BURST_LINES <= BURST_N */

typedef struct
{
    char name[ 12 ];               /* ім'я задачі ("T14_0" тощо) */
    uint32_t iter;                 /* номер ітерації (0..Ni) */
    uint32_t checksum;             /* контрольна сума */
    uint32_t delayTicksOrCycles;   /* затримка або тривалість навантаження */
    uint32_t seed;                 /* "зерно" для checksum = IDX */
    char line1[ BURST_N ][ 64 ];   /* буфер рядків для burst-логів */
    char line2[ BURST_N ][ 64 ];   /* копія для друку (подвійна буферизація) */
    uint8_t bcnt;                  /* скільки рядків накопичено */
} task_context_t;

typedef enum { MODE_DELAY = 0, MODE_BUSY = 1 } run_mode_t;

typedef struct
{
    run_mode_t mode;               /* delay або busy */
    uint8_t burstMode;             /* 0 — звичайний лог; 1 — burst */
    uint32_t baseDelayMs;          /* базова затримка для delay */
    uint32_t baseCycles;           /* базові цикли для busy */
    uint8_t step;                  /* крок зміни параметрів між задачами */
} profile_t;

/* ---------------- Доступ до TLS ---------------- */
static task_context_t * ctx_get( void )
{
    return ( task_context_t * ) pvTaskGetThreadLocalStoragePointer( NULL, TLS_V1 );
}

static profile_t * prof_get( void )
{
    return ( profile_t * ) pvTaskGetThreadLocalStoragePointer( NULL, TLS_V2 );
}

/* ---------------- Вивід ---------------- */
/* Друк без stdio-блокувань; планувальник призупинено, тож блок рядків не розірветься. */
static void out_lines( char lines[][ 64 ], uint8_t n )
{
    vTaskSuspendAll();

    for( uint8_t k = 0; k < n; k++ )
    {
        write( STDOUT_FILENO, lines[ k ], strlen( lines[ k ] ) );
    }

    ( void ) xTaskResumeAll();
}

static void out_text( const char * fmt, ... )
{
    char line[ 1 ][ 64 ];
    va_list ap;

    va_start( ap, fmt );
    vsnprintf( line[ 0 ], sizeof( line[ 0 ] ), fmt, ap );
    va_end( ap );
    out_lines( line, 1 );
}

/* ---------------- Модуль CRC8 SAE J1850 ---------------- */
/* poly 0x1D, init 0xFF, xorout 0xFF, без віддзеркалення. */
static uint8_t crc8_sae_j1850( const uint8_t * data, size_t len )
{
    uint8_t crc = 0xFF;

    for( size_t i = 0; i < len; i++ )
    {
        crc ^= data[ i ];

        for( int b = 0; b < 8; b++ )
        {
            crc = ( crc & 0x80 ) ? ( uint8_t ) ( ( crc << 1 ) ^ 0x1D ) : ( uint8_t ) ( crc << 1 );
        }
    }

    return crc ^ 0xFF;
}

/* Рахує CRC по (iter, seed) поточної задачі і записує в її контекст. */
static void checksum_update( void )
{
    task_context_t * ctx = ctx_get();
    uint8_t buf[ 8 ];

    memcpy( &buf[ 0 ], &ctx->iter, 4 );
    memcpy( &buf[ 4 ], &ctx->seed, 4 );
    ctx->checksum = crc8_sae_j1850( buf, sizeof( buf ) );
}

/* ---------------- Модуль burst-логу ---------------- */
static void burst_flush( void )
{
    task_context_t * ctx = ctx_get();

    if( ctx->bcnt == 0 )
    {
        return;
    }

    memcpy( ctx->line2, ctx->line1, sizeof( ctx->line1 ) ); /* знімок буфера */
    uint8_t n = ctx->bcnt;
    ctx->bcnt = 0;
    out_lines( ctx->line2, n );
}

static void log_iteration( void )
{
    task_context_t * ctx = ctx_get();
    profile_t * prof = prof_get();
    char line[ 64 ];

    snprintf( line, sizeof( line ), "[Task %s] Tick:%lu Iter:%lu Sum:0x%08X\n",
              ctx->name, ( unsigned long ) xTaskGetTickCount(),
              ( unsigned long ) ctx->iter, ( unsigned ) ctx->checksum );

    if( !prof->burstMode )
    {
        char one[ 1 ][ 64 ];
        memcpy( one[ 0 ], line, sizeof( line ) );
        out_lines( one, 1 );
        return;
    }

    memcpy( ctx->line1[ ctx->bcnt ], line, sizeof( line ) );
    ctx->bcnt++;

    if( ctx->bcnt >= BURST_LINES )
    {
        burst_flush();
    }
}

/* ---------------- Модуль навантаження ---------------- */
static void busy_loop( uint32_t cycles )
{
    for( volatile uint32_t i = 0; i < cycles; i++ )
    {
    }
}

static void do_work( void )
{
    task_context_t * ctx = ctx_get();

    if( prof_get()->mode == MODE_DELAY )
    {
        vTaskDelay( pdMS_TO_TICKS( ctx->delayTicksOrCycles ) );
    }
    else
    {
        busy_loop( ctx->delayTicksOrCycles );
    }
}

/* ---------------- Задача ---------------- */
static void vWorker( void * arg )
{
    int i = ( int ) ( uintptr_t ) arg;

    /* 1) Створюємо персональний стан і профіль задачі в купі FreeRTOS. */
    task_context_t * ctx = pvPortMalloc( sizeof( *ctx ) );
    profile_t * prof = pvPortMalloc( sizeof( *prof ) );
    configASSERT( ctx && prof );
    memset( ctx, 0, sizeof( *ctx ) );

    prof->mode = MODE_DELAY;
    prof->burstMode = 1;
    prof->baseDelayMs = BASE_DELAY_MS;
    prof->baseCycles = BASE_CYCLES;
    prof->step = ( prof->mode == MODE_DELAY ) ? STEP_DELAY_MS : ( uint8_t ) ( STEP_CYCLES / 100 );

    snprintf( ctx->name, sizeof( ctx->name ), "T%02d_%d", VARIANT_IDX, i );
    ctx->seed = VARIANT_IDX;
    ctx->delayTicksOrCycles = ( prof->mode == MODE_DELAY )
                              ? prof->baseDelayMs + ( uint32_t ) STEP_DELAY_MS * i
                              : prof->baseCycles + ( uint32_t ) STEP_CYCLES * i;

    /* 2) Кладемо їх у TLS-слоти задачі: V1 = 0, V2 = 1. */
    vTaskSetThreadLocalStoragePointer( NULL, TLS_V1, ctx );
    vTaskSetThreadLocalStoragePointer( NULL, TLS_V2, prof );

    out_text( "Task %s started: delay=%lu ms, TLS[%d]=ctx, TLS[%d]=prof\n",
              ctx->name, ( unsigned long ) ctx->delayTicksOrCycles, TLS_V1, TLS_V2 );

    /* 3) Основний цикл: далі працюємо лише через TLS. */
    for( uint32_t n = 0; n < N_ITER; n++ )
    {
        ctx_get()->iter++;
        checksum_update();
        log_iteration();
        do_work();
    }

    /* 4) Завершення. */
    burst_flush();
    out_text( "Task finished %d (%s), iterations=%lu\n", i, ctx->name, ( unsigned long ) ctx->iter );

    vTaskSetThreadLocalStoragePointer( NULL, TLS_V1, NULL );
    vTaskSetThreadLocalStoragePointer( NULL, TLS_V2, NULL );
    vPortFree( ctx );
    vPortFree( prof );
    vTaskDelete( NULL );
}

/*
 * Idle hook: коли всі vWorker завершились (vTaskDelete) і idle-задача прибрала їх,
 * у системі лишаються тільки службові задачі (idle + timer service) — завершуємо програму.
 */
void vApplicationIdleHook( void )
{
    const UBaseType_t uxServiceTasks = ( configUSE_TIMERS ? 2 : 1 );

    if( uxTaskGetNumberOfTasks() <= uxServiceTasks )
    {
        out_text( "\nAll %d tasks finished, TLS memory freed. Exit.\n", N_TASKS );
        exit( 0 );
    }
}

int main( void )
{
    printf( "ЛР2: TLS — варіант 14, Прожегач Іван\n" );
    printf( "Ntasks=%d, mode=delay, burst=%d, TLS V1/V2=%d/%d, base=%d ms, Ni=%d\n\n",
            N_TASKS, BURST_LINES, TLS_V1, TLS_V2, BASE_DELAY_MS, N_ITER );
    fflush( stdout );

    for( int i = 0; i < N_TASKS; ++i )
    {
        xTaskCreate( vWorker, "Task", 1024, ( void * ) ( uintptr_t ) i, 1, NULL );
    }

    vTaskStartScheduler();

    printf( "vTaskStartScheduler failed\n" );
    return EXIT_FAILURE;
}
