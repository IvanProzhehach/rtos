/*
 * ЛР5: Task notifications та software timers. Варіант 2 (ID 14), Прожегач Іван.
 * Моніторинг псевдотемператури: Sensor -> Control -> Display через xTaskNotify.
 * У value: [номер вимірювання : 16 біт | температура*10 : 16 біт].
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

#ifndef NOTIFY_OVERWRITE
    #define NOTIFY_OVERWRITE    1
#endif
#ifndef CONTROL_SLOW
    #define CONTROL_SLOW        0
#endif

#define POLL_PERIOD_MS          200
#define OVERHEAT_TIMEOUT_MS     3000
#define CONTROL_WORK_MS         ( CONTROL_SLOW ? 500 : 0 )
#define TEMP_LIMIT_X10          800        /* 80.0 °C */
#define TEST_DURATION_MS        18000

#define ST_OK                   1
#define ST_OVERHEAT             2
#define ST_ALARM                3
#define PACK( hi, lo )          ( ( ( uint32_t ) ( hi ) << 16 ) | ( ( uint32_t ) ( lo ) & 0xFFFF ) )
#define HI( v )                 ( ( v ) >> 16 )
#define LO( v )                 ( ( v ) & 0xFFFF )

static TaskHandle_t xSensor, xControl, xDisplay;
static TimerHandle_t xPollTimer, xOverheatTimer;
static volatile uint32_t ulLastTempX10;

static uint32_t ulSamples, ulRejected, ulSkipped, ulProcessed;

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

static void vPollTimerCb( TimerHandle_t t )
{
    ( void ) t;
    xTaskNotifyGive( xSensor );
}

static void vOverheatTimerCb( TimerHandle_t t )
{
    ( void ) t;

    if( ulLastTempX10 > TEMP_LIMIT_X10 )
    {
        xTaskNotify( xDisplay, PACK( ST_ALARM, ulLastTempX10 ), eSetValueWithOverwrite );
    }
}

static void vSensorTask( void * arg )
{
    ( void ) arg;
    int32_t temp = 700;
    uint16_t seq = 0;

    for( ;; )
    {
        ulTaskNotifyTake( pdTRUE, portMAX_DELAY );

        /* Ціль за сценарієм: 0–3 с 74 °C, 3–5 с 83 °C, 5–8 с 74 °C,
           8–14 с 87 °C, далі 72 °C; шум ±1 °C. */
        uint32_t k = seq % 90;
        int32_t target = ( k < 15 ) ? 740 : ( k < 25 ) ? 830 : ( k < 40 ) ? 740 : ( k < 70 ) ? 870 : 720;
        temp += ( target - temp ) / 3 + ( rand() % 21 ) - 10;

        seq++;
        ulSamples++;
        uint32_t value = PACK( seq, temp );

#if NOTIFY_OVERWRITE
        xTaskNotify( xControl, value, eSetValueWithOverwrite );
#else
        if( xTaskNotify( xControl, value, eSetValueWithoutOverwrite ) != pdPASS )
        {
            ulRejected++;
            say( "%6lu  [Sensor ] #%u %.1f°C ВІДХИЛЕНО: попереднє значення ще не прочитане\n",
                 now(), seq, temp / 10.0 );
        }
#endif
    }
}

static void vControlTask( void * arg )
{
    ( void ) arg;
    uint32_t value;
    uint16_t lastSeq = 0;
    uint32_t prevStatus = 0;

    for( ;; )
    {
        xTaskNotifyWait( 0, 0xFFFFFFFF, &value, portMAX_DELAY );

        uint16_t seq = ( uint16_t ) HI( value );
        uint32_t tX10 = LO( value );
        uint16_t gap = ( uint16_t ) ( seq - lastSeq - 1 );

        if( lastSeq != 0 && gap > 0 )
        {
            ulSkipped += gap;
#if NOTIFY_OVERWRITE
            say( "%6lu  [Control] отримав #%u, а %u попередніх вимірювань перезаписано\n", now(), seq, gap );
#endif
        }
        lastSeq = seq;
        ulProcessed++;
        ulLastTempX10 = tX10;

        uint32_t status = ( tX10 > TEMP_LIMIT_X10 ) ? ST_OVERHEAT : ST_OK;

        if( status == ST_OVERHEAT && prevStatus != ST_OVERHEAT )
        {
            xTimerStart( xOverheatTimer, 0 );
        }
        else if( status == ST_OK && prevStatus == ST_OVERHEAT )
        {
            xTimerStop( xOverheatTimer, 0 );
        }
        prevStatus = status;

        xTaskNotify( xDisplay, PACK( status, tX10 ), eSetValueWithOverwrite );

        if( CONTROL_WORK_MS )
        {
            vTaskDelay( pdMS_TO_TICKS( CONTROL_WORK_MS ) );
        }
    }
}

static void vDisplayTask( void * arg )
{
    ( void ) arg;
    uint32_t value;

    for( ;; )
    {
        xTaskNotifyWait( 0, 0xFFFFFFFF, &value, portMAX_DELAY );
        double t = LO( value ) / 10.0;

        switch( HI( value ) )
        {
            case ST_OK:
                say( "%6lu  [Display] %5.1f°C  OK\n", now(), t );
                break;

            case ST_OVERHEAT:
                say( "%6lu  [Display] %5.1f°C  OVERHEAT (> %.1f)\n", now(), t, TEMP_LIMIT_X10 / 10.0 );
                break;

            case ST_ALARM:
                say( "%6lu  [Display] !!! АВАРІЯ: перегрів триває > %d мс, %.1f°C !!!\n",
                     now(), OVERHEAT_TIMEOUT_MS, t );
                break;
        }
    }
}

static void vReport( void * arg )
{
    ( void ) arg;
    vTaskDelay( pdMS_TO_TICKS( TEST_DURATION_MS ) );
    vTaskSuspendAll();
    say( "\n=== Підсумок за %d мс: %s, Control %s ===\n", TEST_DURATION_MS,
         NOTIFY_OVERWRITE ? "eSetValueWithOverwrite" : "eSetValueWithoutOverwrite",
         CONTROL_SLOW ? "повільний (500 мс)" : "швидкий" );
    say( "вимірювань=%lu  оброблено=%lu  перезаписано=%lu  відхилено=%lu\n",
         ( unsigned long ) ulSamples, ( unsigned long ) ulProcessed,
         ( unsigned long ) ( NOTIFY_OVERWRITE ? ulSkipped : 0 ), ( unsigned long ) ulRejected );
    exit( 0 );
}

int main( void )
{
    srand( 14 );

    say( "ЛР5: Task notifications та software timers — варіант 2 (ID 14), Прожегач Іван\n" );
    say( "Режим: %s, ControlTask %s, поріг %.1f°C\n\n",
         NOTIFY_OVERWRITE ? "eSetValueWithOverwrite" : "eSetValueWithoutOverwrite",
         CONTROL_SLOW ? "повільний (500 мс)" : "швидкий", TEMP_LIMIT_X10 / 10.0 );

    /* Display найвищий, щоб ALARM не перезаписався статусом від Control. */
    xTaskCreate( vDisplayTask, "Display", 1024, NULL, 4, &xDisplay );
    xTaskCreate( vControlTask, "Control", 1024, NULL, 2, &xControl );
    xTaskCreate( vSensorTask, "Sensor", 1024, NULL, 3, &xSensor );
    xTaskCreate( vReport, "Report", 1024, NULL, configMAX_PRIORITIES - 2, NULL );

    xPollTimer = xTimerCreate( "Poll", pdMS_TO_TICKS( POLL_PERIOD_MS ), pdTRUE, NULL, vPollTimerCb );
    xOverheatTimer = xTimerCreate( "Overheat", pdMS_TO_TICKS( OVERHEAT_TIMEOUT_MS ), pdFALSE, NULL, vOverheatTimerCb );
    configASSERT( xPollTimer && xOverheatTimer );
    xTimerStart( xPollTimer, 0 );

    vTaskStartScheduler();

    say( "vTaskStartScheduler failed\n" );
    return EXIT_FAILURE;
}
