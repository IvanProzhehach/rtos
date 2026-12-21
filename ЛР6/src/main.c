/*
 * ЛР6: Stream і message buffers, event groups. Варіант 4 (ID 14), Прожегач Іван: мережевий шлюз.
 * NetRx -> stream buffer -> FrameBuilder -> message buffer -> Router; Monitor чекає біти event group.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "FreeRTOS.h"
#include "task.h"
#include "stream_buffer.h"
#include "message_buffer.h"
#include "event_groups.h"

#define START   0x7E
#define STOP    0x7F

#define LINK_UP       ( 1 << 0 )
#define FRAME_ERROR   ( 1 << 1 )
#define ROUTER_BUSY   ( 1 << 2 )

static StreamBufferHandle_t xStream;
static MessageBufferHandle_t xFrames;
static EventGroupHandle_t xEvents;
static int iGood, iBad, iLost;

/* write() замість printf: у POSIX-порті stdio з кількох задач може зависнути. */
static void say( const char * fmt, ... )
{
    char buf[ 160 ];
    va_list ap;
    va_start( ap, fmt );
    int n = vsnprintf( buf, sizeof buf, fmt, ap );
    va_end( ap );
    write( STDOUT_FILENO, buf, n );
}

/* Фрейм: START, адресат ('A' або 'B'), довжина, текст, STOP. */
static void vNetRxTask( void * arg )
{
    for( int n = 1;; n++ )
    {
        uint8_t f[ 24 ];
        int len = snprintf( ( char * ) f + 3, 16, "PING#%d", n );

        f[ 0 ] = START;
        f[ 1 ] = 'A' + n % 2;
        f[ 2 ] = len;
        f[ 3 + len ] = ( n % 4 == 0 ) ? 0x00 : STOP;      /* кожен 4-й фрейм без стоп-байта */

        for( int i = 0; i < len + 4; i += 4 )             /* байти йдуть у потік по 4 */
            xStreamBufferSend( xStream, f + i, len + 4 - i < 4 ? len + 4 - i : 4, 0 );

        vTaskDelay( pdMS_TO_TICKS( 100 ) );
    }
}

static uint8_t next( void )
{
    uint8_t b;
    xStreamBufferReceive( xStream, &b, 1, portMAX_DELAY );
    return b;
}

static void vFrameBuilderTask( void * arg )
{
    for( ;; )
    {
        while( next() != START );

        uint8_t msg[ 18 ];
        msg[ 0 ] = next();
        msg[ 1 ] = next();
        for( int i = 0; i < msg[ 1 ]; i++ )
            msg[ 2 + i ] = next();

        if( next() != STOP )
        {
            iBad++;
            xEventGroupSetBits( xEvents, FRAME_ERROR );
            continue;
        }

        iGood++;
        if( iGood == 1 )
            xEventGroupSetBits( xEvents, LINK_UP );        /* перший коректний фрейм */
        if( xMessageBufferSend( xFrames, msg, 2 + msg[ 1 ], 0 ) == 0 )
        {
            iLost++;
            xEventGroupSetBits( xEvents, ROUTER_BUSY );
        }
    }
}

static void vRouterTask( void * arg )
{
    uint8_t msg[ 18 ];

    for( ;; )
    {
        xMessageBufferReceive( xFrames, msg, sizeof msg, portMAX_DELAY );
        say( "%6lu  [Router] порт %c: %.*s\n", ( unsigned long ) xTaskGetTickCount(), msg[ 0 ], msg[ 1 ], msg + 2 );

        /* З 3-ї по 5-у секунду вихідний канал "тормозить", message buffer переповнюється. */
        TickType_t t = xTaskGetTickCount();
        vTaskDelay( pdMS_TO_TICKS( t >= 3000 && t < 5000 ? 400 : 20 ) );
    }
}

static void vMonitorTask( void * arg )
{
    for( ;; )
    {
        EventBits_t b = xEventGroupWaitBits( xEvents, LINK_UP | FRAME_ERROR | ROUTER_BUSY,
                                             pdTRUE, pdFALSE, pdMS_TO_TICKS( 100 ) );
        unsigned long t = xTaskGetTickCount();

        if( b & LINK_UP )     say( "%6lu  [Monitor] LINK_UP\n", t );
        if( b & FRAME_ERROR ) say( "%6lu  [Monitor] FRAME_ERROR: немає стоп-байта, фрейм відкинуто\n", t );
        if( b & ROUTER_BUSY ) say( "%6lu  [Monitor] ROUTER_BUSY: message buffer повний, фрейм втрачено\n", t );

        if( t >= 8000 )
        {
            say( "\nПідсумок: прийнято=%d  битих=%d  втрачено=%d\n", iGood, iBad, iLost );
            exit( 0 );
        }
    }
}

int main( void )
{
    xStream = xStreamBufferCreate( 64, 1 );
    xFrames = xMessageBufferCreate( 64 );
    xEvents = xEventGroupCreate();

    xTaskCreate( vNetRxTask, "NetRx", 1024, NULL, 2, NULL );
    xTaskCreate( vFrameBuilderTask, "FrameBuilder", 1024, NULL, 3, NULL );
    xTaskCreate( vRouterTask, "Router", 1024, NULL, 2, NULL );
    xTaskCreate( vMonitorTask, "Monitor", 1024, NULL, 4, NULL );

    vTaskStartScheduler();
    return 1;
}
