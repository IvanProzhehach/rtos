/*
 * ЛР4: Семафори та м'ютекси. Варіант 14, Прожегач Іван: спільний екран LCD.
 * LAB4_DEMO: 1 — binary semaphore, 2 — counting semaphore, 3 — mutex.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#ifndef LAB4_DEMO
    #define LAB4_DEMO    3
#endif
#ifndef USE_MUTEX
    #define USE_MUTEX    1
#endif

#define TEST_DURATION_MS    5000

/* write() замість printf: у POSIX-порті stdio з кількох задач може зависнути. */
static void say( const char * fmt, ... )
{
    char buf[ 160 ];
    va_list ap;
    va_start( ap, fmt );
    int n = vsnprintf( buf, sizeof buf, fmt, ap );
    va_end( ap );
    write( STDOUT_FILENO, buf, n < ( int ) sizeof buf ? n : ( int ) sizeof buf - 1 );
}

static unsigned long now( void )
{
    return ( unsigned long ) xTaskGetTickCount();
}

#if LAB4_DEMO == 1
static SemaphoreHandle_t xSignal;

static void vSender( void * arg )
{
    ( void ) arg;
    uint32_t n = 0;

    for( ;; )
    {
        vTaskDelay( pdMS_TO_TICKS( 700 ) );
        say( "%6lu  [Sender]   подаю сигнал #%lu (xSemaphoreGive)\n", now(), ( unsigned long ) ++n );
        xSemaphoreGive( xSignal );
    }
}

static void vReceiver( void * arg )
{
    ( void ) arg;

    for( ;; )
    {
        if( xSemaphoreTake( xSignal, portMAX_DELAY ) == pdTRUE )
        {
            say( "%6lu  [Receiver] сигнал отримано, обробляю\n", now() );
        }
    }
}

#endif

#if LAB4_DEMO == 2
#define POOL_SIZE    2
#define POOL_USERS   4
static SemaphoreHandle_t xPool;

static void vPoolUser( void * arg )
{
    int id = ( int ) ( uintptr_t ) arg;
    const TickType_t xWork = pdMS_TO_TICKS( 600 + 150 * id );

    for( ;; )
    {
        if( xSemaphoreTake( xPool, 0 ) != pdTRUE )
        {
            say( "%6lu  [User%d] усі ресурси зайняті, чекаю...\n", now(), id );
            xSemaphoreTake( xPool, portMAX_DELAY );
        }

        say( "%6lu  [User%d] взяв ресурс   (вільно: %lu/%d)\n",
             now(), id, ( unsigned long ) uxSemaphoreGetCount( xPool ), POOL_SIZE );
        vTaskDelay( xWork );
        xSemaphoreGive( xPool );
        say( "%6lu  [User%d] звільнив ресурс (вільно: %lu/%d)\n",
             now(), id, ( unsigned long ) uxSemaphoreGetCount( xPool ), POOL_SIZE );
        vTaskDelay( pdMS_TO_TICKS( 200 ) );
    }
}

#endif

#if LAB4_DEMO == 3
#define PAINTERS    3
static SemaphoreHandle_t xLcdMutex;

/* Повільний LCD: кожен символ 2 мс, тому без м'ютекса рядки перемішуються. */
static void lcd_draw( const char * text )
{
    for( const char * p = text; *p; p++ )
    {
        write( STDOUT_FILENO, p, 1 );
        vTaskDelay( pdMS_TO_TICKS( 2 ) );
    }
}

static void vPainter( void * arg )
{
    int id = ( int ) ( uintptr_t ) arg;
    const char * shape[ PAINTERS ] = { "circle", "square", "triangle" };
    char line[ 128 ];

    for( ;; )
    {
        TickType_t xAsked = xTaskGetTickCount();
        const char * pcHolder = NULL;

#if USE_MUTEX
        if( xSemaphoreTake( xLcdMutex, 0 ) != pdTRUE )
        {
            TaskHandle_t h = xSemaphoreGetMutexHolder( xLcdMutex );
            pcHolder = h ? pcTaskGetName( h ) : "?";
            xSemaphoreTake( xLcdMutex, portMAX_DELAY );
        }
#endif
        unsigned long waited = ( unsigned long ) ( xTaskGetTickCount() - xAsked );

        if( pcHolder )
        {
            snprintf( line, sizeof( line ), "%6lu  [LCD] Painter%d: Drawing %s... Done.  (чекав %lu мс, LCD тримав %s)\n",
                      now(), id, shape[ id - 1 ], waited, pcHolder );
        }
        else
        {
            snprintf( line, sizeof( line ), "%6lu  [LCD] Painter%d: Drawing %s... Done.\n",
                      now(), id, shape[ id - 1 ] );
        }

        lcd_draw( line );

#if USE_MUTEX
        xSemaphoreGive( xLcdMutex );
#endif

        vTaskDelay( pdMS_TO_TICKS( 30 + 20 * id ) );
    }
}

#endif

static void vStop( void * arg )
{
    ( void ) arg;
    vTaskDelay( pdMS_TO_TICKS( TEST_DURATION_MS ) );
    vTaskSuspendAll();
    say( "\n=== кінець демонстрації (%d мс) ===\n", TEST_DURATION_MS );
    exit( 0 );
}

int main( void )
{
    say( "ЛР4: Семафори та м'ютекси — варіант 14, Прожегач Іван\n" );

#if LAB4_DEMO == 1
    say( "Демо 1: Binary Semaphore (Sender -> Receiver)\n\n" );
    xSignal = xSemaphoreCreateBinary();
    configASSERT( xSignal );
    xTaskCreate( vSender, "Sender", 1024, NULL, 1, NULL );
    xTaskCreate( vReceiver, "Receiver", 1024, NULL, 2, NULL );

#elif LAB4_DEMO == 2
    say( "Демо 2: Counting Semaphore (пул %d ресурсів, %d задачі)\n\n", POOL_SIZE, POOL_USERS );
    xPool = xSemaphoreCreateCounting( POOL_SIZE, POOL_SIZE );
    configASSERT( xPool );
    for( int i = 1; i <= POOL_USERS; i++ )
    {
        char name[ 8 ];
        snprintf( name, sizeof( name ), "User%d", i );
        xTaskCreate( vPoolUser, name, 1024, ( void * ) ( uintptr_t ) i, 1, NULL );
    }

#else
    say( "Демо 3 (варіант 14): спільний екран LCD, %s\n\n",
         USE_MUTEX ? "доступ через Mutex" : "БЕЗ м'ютекса (USE_MUTEX=0)" );
    xLcdMutex = xSemaphoreCreateMutex();
    configASSERT( xLcdMutex );
    for( int i = 1; i <= PAINTERS; i++ )
    {
        char name[ 10 ];
        snprintf( name, sizeof( name ), "Painter%d", i );
        xTaskCreate( vPainter, name, 1024, ( void * ) ( uintptr_t ) i, 1, NULL );
    }
#endif

    xTaskCreate( vStop, "Stop", 1024, NULL, configMAX_PRIORITIES - 2, NULL );
    vTaskStartScheduler();

    say( "vTaskStartScheduler failed\n" );
    return EXIT_FAILURE;
}
