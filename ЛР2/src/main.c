/*
 * ЛР2: Thread Local Storage Pointers. Варіант 14, Прожегач Іван.
 * 5 задач, delay 110 + 7*i мс, burst 4, TLS V1/V2 = 0/1, Ni = 64.
 * Стан задачі лежить у її TLS-слотах, тому модулі нижче не мають глобальних змінних.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"

#define VARIANT_IDX         14
#define N_TASKS             5
#define TLS_V1              0      /* task_context_t */
#define TLS_V2              1      /* profile_t */
#define BURST_LINES         4
#define BASE_DELAY_MS       110
#define BASE_CYCLES         0
#define STEP_DELAY_MS       7
#define STEP_CYCLES         800
#define N_ITER              ( 10 * N_TASKS + VARIANT_IDX )

/* Структури з методички */
#define BURST_N             5

typedef struct
{
    char name[ 12 ];
    uint32_t iter;
    uint32_t checksum;
    uint32_t delayTicksOrCycles;
    uint32_t seed;
    char line1[ BURST_N ][ 64 ];   /* burst-буфер */
    char line2[ BURST_N ][ 64 ];   /* копія для друку */
    uint8_t bcnt;
} task_context_t;

typedef enum { MODE_DELAY = 0, MODE_BUSY = 1 } run_mode_t;

typedef struct
{
    run_mode_t mode;
    uint8_t burstMode;
    uint32_t baseDelayMs;
    uint32_t baseCycles;
    uint8_t step;
} profile_t;

static task_context_t * ctx_get( void )
{
    return ( task_context_t * ) pvTaskGetThreadLocalStoragePointer( NULL, TLS_V1 );
}

static profile_t * prof_get( void )
{
    return ( profile_t * ) pvTaskGetThreadLocalStoragePointer( NULL, TLS_V2 );
}

/* Планувальник призупинено, тож блок рядків не розірветься. */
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

/* CRC-8 SAE J1850: poly 0x1D, init 0xFF, xorout 0xFF. */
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

static void checksum_update( void )
{
    task_context_t * ctx = ctx_get();
    uint8_t buf[ 8 ];

    memcpy( &buf[ 0 ], &ctx->iter, 4 );
    memcpy( &buf[ 4 ], &ctx->seed, 4 );
    ctx->checksum = crc8_sae_j1850( buf, sizeof( buf ) );
}

static void burst_flush( void )
{
    task_context_t * ctx = ctx_get();

    if( ctx->bcnt == 0 )
    {
        return;
    }

    memcpy( ctx->line2, ctx->line1, sizeof( ctx->line1 ) );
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

static void vWorker( void * arg )
{
    int i = ( int ) ( uintptr_t ) arg;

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

    vTaskSetThreadLocalStoragePointer( NULL, TLS_V1, ctx );
    vTaskSetThreadLocalStoragePointer( NULL, TLS_V2, prof );

    out_text( "Task %s started: delay=%lu ms, TLS[%d]=ctx, TLS[%d]=prof\n",
              ctx->name, ( unsigned long ) ctx->delayTicksOrCycles, TLS_V1, TLS_V2 );

    for( uint32_t n = 0; n < N_ITER; n++ )
    {
        ctx_get()->iter++;
        checksum_update();
        log_iteration();
        do_work();
    }

    burst_flush();
    out_text( "Task finished %d (%s), iterations=%lu\n", i, ctx->name, ( unsigned long ) ctx->iter );

    vTaskSetThreadLocalStoragePointer( NULL, TLS_V1, NULL );
    vTaskSetThreadLocalStoragePointer( NULL, TLS_V2, NULL );
    vPortFree( ctx );
    vPortFree( prof );
    vTaskDelete( NULL );
}

/* Лишились тільки idle і timer service — усі vWorker завершились. */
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
