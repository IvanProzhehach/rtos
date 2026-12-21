/*
 * ЛР3: Черги. Варіант 4 (ID 14), Прожегач Іван.
 * char[16], тайм-аут відправки 100 мс, прийому 1000 мс, рядки "MsgN".
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"

#ifndef PRODUCER_HIGHER
    #define PRODUCER_HIGHER    1
#endif
#ifndef QUEUE_LEN
    #define QUEUE_LEN          10
#endif

#define MSG_SIZE               16
#define SEND_TIMEOUT_MS        100
#define RECV_TIMEOUT_MS        1000
#define BURST_SIZE             3
#define PRODUCER_PAUSE_MS      200
#define SLEEP_EVERY            12
#define PRODUCER_SLEEP_MS      1500
#define CONSUMER_WORK_MS       150
#define TEST_DURATION_MS       6000

typedef char message_t[ MSG_SIZE ];

static QueueHandle_t qData;

static uint32_t ulSent, ulFull, ulReceived, ulTimeouts;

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

static void vProducer( void * arg )
{
    ( void ) arg;
    message_t msg;
    uint32_t n = 0;

    for( ;; )
    {
        for( int b = 0; b < BURST_SIZE; b++ )
        {
            n++;
            snprintf( msg, sizeof( msg ), "Msg%lu", ( unsigned long ) n );

            if( xQueueSend( qData, msg, pdMS_TO_TICKS( SEND_TIMEOUT_MS ) ) == pdPASS )
            {
                ulSent++;
                say( "%6lu  [Producer] sent \"%s\"   (у черзі: %lu/%d)\n",
                     now(), msg, ( unsigned long ) uxQueueMessagesWaiting( qData ), QUEUE_LEN );
            }
            else
            {
                ulFull++;
                say( "%6lu  [Producer] queue full! \"%s\" втрачено після %d мс очікування\n",
                     now(), msg, SEND_TIMEOUT_MS );
            }

            if( n % SLEEP_EVERY == 0 )
            {
                say( "%6lu  [Producer] сон %d мс (довше за тайм-аут Consumer)\n", now(), PRODUCER_SLEEP_MS );
                vTaskDelay( pdMS_TO_TICKS( PRODUCER_SLEEP_MS ) );
            }
        }

        vTaskDelay( pdMS_TO_TICKS( PRODUCER_PAUSE_MS ) );
    }
}

static void vConsumer( void * arg )
{
    ( void ) arg;
    message_t msg;

    for( ;; )
    {
        if( xQueueReceive( qData, msg, pdMS_TO_TICKS( RECV_TIMEOUT_MS ) ) == pdPASS )
        {
            ulReceived++;
            say( "%6lu  [Consumer] got  \"%s\"   (залишилось: %lu)\n",
                 now(), msg, ( unsigned long ) uxQueueMessagesWaiting( qData ) );
        }
        else
        {
            ulTimeouts++;
            say( "%6lu  [Consumer] timeout waiting for data (%d мс)\n", now(), RECV_TIMEOUT_MS );
        }

        vTaskDelay( pdMS_TO_TICKS( CONSUMER_WORK_MS ) );
    }
}

static void vReport( void * arg )
{
    ( void ) arg;
    vTaskDelay( pdMS_TO_TICKS( TEST_DURATION_MS ) );
    vTaskSuspendAll();

    say( "\n=== Підсумок за %d мс: QUEUE_LEN=%d, %s ===\n", TEST_DURATION_MS, QUEUE_LEN,
         PRODUCER_HIGHER ? "Producer(2) > Consumer(1)" : "Consumer(2) > Producer(1)" );
    say( "sent=%lu  queue_full=%lu  received=%lu  recv_timeouts=%lu\n",
         ( unsigned long ) ulSent, ( unsigned long ) ulFull,
         ( unsigned long ) ulReceived, ( unsigned long ) ulTimeouts );
    vTaskEndScheduler();
}

int main( void )
{
    say( "ЛР3: Черги — варіант 4 (ID 14), Прожегач Іван\n" );
    say( "char[%d], send timeout %d мс, recv timeout %d мс, QUEUE_LEN=%d, %s\n\n",
         MSG_SIZE, SEND_TIMEOUT_MS, RECV_TIMEOUT_MS, QUEUE_LEN,
         PRODUCER_HIGHER ? "Producer > Consumer" : "Consumer > Producer" );
    say( "  tick  подія\n" );

    qData = xQueueCreate( QUEUE_LEN, sizeof( message_t ) );
    configASSERT( qData );

    UBaseType_t prodPrio = PRODUCER_HIGHER ? 2 : 1;
    UBaseType_t consPrio = PRODUCER_HIGHER ? 1 : 2;

    xTaskCreate( vProducer, "Producer", 1024, NULL, prodPrio, NULL );
    xTaskCreate( vConsumer, "Consumer", 1024, NULL, consPrio, NULL );
    xTaskCreate( vReport, "Report", 1024, NULL, configMAX_PRIORITIES - 2, NULL );

    vTaskStartScheduler();
    return EXIT_SUCCESS;
}
