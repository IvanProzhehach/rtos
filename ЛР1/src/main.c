/*
 * ЛР1: Вступ у FreeRTOS, періодичні задачі. Варіант 14, Прожегач Іван (префікс PRIV_).
 *
 *   T1 = 13 + 14 mod 7 = 13 мс    C1 = 2 + 14 mod 3       = 4 мс
 *   T2 = 21 + 14 mod 5 = 25 мс    C2 = 3 + (14/3) mod 3   = 4 мс
 *   T3 = 34 + 14 mod 9 = 39 мс    C3 = 4 + (14/5) mod 3   = 6 мс
 *   14 mod 2 == 0  ->  τ1 > τ2 > τ3
 *
 * Перемикачі: LAB_EQUAL_PRIORITY (0/1) і configUSE_TIME_SLICING (0/1).
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"

#ifndef LAB_EQUAL_PRIORITY
    #define LAB_EQUAL_PRIORITY    0
#endif

#define TEST_MS     1950   /* два гіперперіоди: НСК(13, 25, 39) = 975 мс */
#define MAX_JOBS    160    /* τ1 за 1950 мс запускається 150 разів */

typedef struct
{
    const char * name;
    TickType_t period, work;
    UBaseType_t prio;
    TaskHandle_t handle;
    volatile TickType_t cpu;                      /* скільки тіків задача була на процесорі */
    uint32_t jobs;
    TickType_t release[ MAX_JOBS ], start[ MAX_JOBS ], finish[ MAX_JOBS ];
} ptask_t;

#define P( p )    ( LAB_EQUAL_PRIORITY ? 2 : ( p ) )
static ptask_t tasks[ 3 ] =
{
    { "PRIV_Tau1", 13, 4, P( 4 ) },
    { "PRIV_Tau2", 25, 4, P( 3 ) },
    { "PRIV_Tau3", 39, 6, P( 2 ) },
};

/* printf через write(): у POSIX-порті stdio з кількох задач може зависнути. */
static void say( const char * fmt, ... )
{
    char buf[ 256 ];
    va_list ap;
    va_start( ap, fmt );
    int n = vsnprintf( buf, sizeof buf, fmt, ap );
    va_end( ap );
    write( STDOUT_FILENO, buf, n < ( int ) sizeof buf ? n : ( int ) sizeof buf - 1 );
}

/* Кожен tick (1 мс) додаємо тік задачі, яка зараз на процесорі. */
void vApplicationTickHook( void )
{
    TaskHandle_t cur = xTaskGetCurrentTaskHandle();
    for( int k = 0; k < 3; k++ )
        if( tasks[ k ].handle == cur ) tasks[ k ].cpu++;
}

static void vPeriodicTask( void * arg )
{
    ptask_t * t = arg;
    TickType_t release = 0;

    for( ;; )
    {
        vTaskDelayUntil( &release, t->period );   /* чекаємо початку періоду */

        TickType_t start = xTaskGetTickCount();
        TickType_t target = t->cpu + t->work;
        while( t->cpu < target ) { }              /* "робота": Ci мс процесорного часу */

        if( t->jobs < MAX_JOBS )
        {
            t->release[ t->jobs ] = release;
            t->start[ t->jobs ] = start;
            t->finish[ t->jobs ] = xTaskGetTickCount();
            t->jobs++;
        }
    }
}

static void vMonitorTask( void * arg )
{
    ( void ) arg;
    vTaskDelay( TEST_MS );
    vTaskSuspendAll();                            /* зупиняємо задачі на час друку */

    say( "\n=== Лог (перші 8 запусків кожної задачі, час у tick = мс) ===\n" );
    for( int k = 0; k < 3; k++ )
        for( uint32_t j = 0; j < 8; j++ )
            say( "[%s] job %2u  release=%4lu  start=%4lu  finish=%4lu  (затримка старту %lu)\n",
                 tasks[ k ].name, j, ( unsigned long ) tasks[ k ].release[ j ],
                 ( unsigned long ) tasks[ k ].start[ j ], ( unsigned long ) tasks[ k ].finish[ j ],
                 ( unsigned long ) ( tasks[ k ].start[ j ] - tasks[ k ].release[ j ] ) );

    say( "\n=== Статистика за %d мс (time slicing = %d, пріоритети: %s) ===\n",
         TEST_MS, configUSE_TIME_SLICING, LAB_EQUAL_PRIORITY ? "рівні" : "τ1>τ2>τ3" );
    say( "%-10s %4s %4s %4s %6s %8s %8s %7s\n", "task", "T", "C", "prio", "jobs", "min_lat", "max_lat", "jitter" );

    for( int k = 0; k < 3; k++ )
    {
        ptask_t * t = &tasks[ k ];
        TickType_t lo = portMAX_DELAY, hi = 0;
        for( uint32_t j = 0; j < t->jobs; j++ )
        {
            TickType_t lat = t->start[ j ] - t->release[ j ];
            if( lat < lo ) lo = lat;
            if( lat > hi ) hi = lat;
        }
        say( "%-10s %4lu %4lu %4lu %6u %8lu %8lu %7lu\n", t->name, ( unsigned long ) t->period,
             ( unsigned long ) t->work, ( unsigned long ) t->prio, t->jobs,
             ( unsigned long ) lo, ( unsigned long ) hi, ( unsigned long ) ( hi - lo ) );
    }

    say( "\nlat = start - release (мс), jitter = max_lat - min_lat (мс)\n" );
    vTaskEndScheduler();                          /* зупиняє tick і повертає з vTaskStartScheduler() */
}

int main( void )
{
    say( "ЛР1: Вступ у FreeRTOS — варіант 14, Прожегач Іван\n" );
    say( "configUSE_TIME_SLICING = %d, пріоритети: %s\n",
         configUSE_TIME_SLICING, LAB_EQUAL_PRIORITY ? "рівні (2,2,2)" : "τ1=4 > τ2=3 > τ3=2" );

    for( int k = 0; k < 3; k++ )
        xTaskCreate( vPeriodicTask, tasks[ k ].name, configMINIMAL_STACK_SIZE,
                     &tasks[ k ], tasks[ k ].prio, &tasks[ k ].handle );

    xTaskCreate( vMonitorTask, "PRIV_Monitor", configMINIMAL_STACK_SIZE, NULL, configMAX_PRIORITIES - 2, NULL );
    vTaskStartScheduler();                        /* повертається після vTaskEndScheduler() */
    return EXIT_SUCCESS;
}
