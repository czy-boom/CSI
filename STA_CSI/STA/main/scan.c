/* Sniffing WiFi Station / UDP client who prints out CSI values which describe the channel
   between both ESP32 boards (client and server)

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <string.h>
#include <sys/param.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "tcpip_adapter.h"
#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include <lwip/netdb.h>
#include "driver/uart.h"
#include "structures.h"
#include "math.h"
#include "scan.h"

#define EX_UART_NUM UART_NUM_0
#define PATTERN_CHR_NUM    (3)         /*!< Set the number of consecutive and identical characters received by receiver which defines a UART pattern*/
#define BUF_SIZE (132) 
#define RD_BUF_SIZE (BUF_SIZE)

#define UART_BUF_SIZE (2048) 
#define ECHO_TXD  (UART_PIN_NO_CHANGE)
#define ECHO_RXD  (UART_PIN_NO_CHANGE)
#define ECHO_RTS  (UART_PIN_NO_CHANGE)
#define ECHO_CTS  (UART_PIN_NO_CHANGE)

#define TCP_PORT 3000
#define UDP_PORT 4000

#define CONFIG_EXAMPLE_IPV4

/* FreeRTOS event group to signal when we are connected*/
static EventGroupHandle_t wifi_event_group;

/* The event group allows multiple bits for each event, but we only care about one event
 * - are we connected to the AP with an IP? */
const int CONNECTED_BIT = BIT0;
const int DISCONNECTED_BIT = BIT1;

static const char *TAG = "wifi station";
static const char *TAG2 = "socket2 test";
static bool can_print = 1;
static int s_retry_num = 0;
static uint8_t current_apbssid = 0;//以ap的bssid的最后一位作为标识
//static bool reconnect = true;
static esp_netif_t *netif_ap = NULL;
static esp_netif_t *netif_sta = NULL;

static uint32_t serial_num = 0; //serial number of csi_recv
static uint32_t serial_num_pre = 0; //serial number of csi_recv
static int rssi_pre = 0;
int16_t csi_buf_pre[128];
// static QueueHandle_t uart0_queue;
int connected = 0;
int16_t csi_postback[BUF_SIZE] = {-1,-1,-1,-1,-1};        // 存放需回传的CSI

// SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
SemaphoreHandle_t mutex;

static void start_handler(void *arg, esp_event_base_t event_base,
                           int32_t event_id, void *event_data)
{
	ESP_LOGI(TAG, "Starting esp_wifi_connect");
    esp_wifi_connect();
}

static void got_ip_handler(void *arg, esp_event_base_t event_base,
                           int32_t event_id, void *event_data)
{
    ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
    ESP_LOGI(TAG, "got ip:%s", ip4addr_ntoa(&event->ip_info.ip));
    s_retry_num = 0;
    connected = 1;

    xEventGroupClearBits(wifi_event_group, DISCONNECTED_BIT);
    xEventGroupSetBits(wifi_event_group, CONNECTED_BIT);
}

static void connect_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
	wifi_event_sta_connected_t* event = ( wifi_event_sta_connected_t*) event_data;
	ESP_LOGI(TAG, "connect to AP: "MACSTR" ", MAC2STR(event->bssid));
	
	printf("current_apbssid=%02x\n", current_apbssid);	
	printf("event->bssid[5]=%02x\n", event->bssid[5]);	

	current_apbssid = event->bssid[5];

    xEventGroupClearBits(wifi_event_group, DISCONNECTED_BIT);
    xEventGroupSetBits(wifi_event_group, CONNECTED_BIT);
    // connected = 1;
}

static void disconnect_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY) {
		wifi_event_sta_disconnected_t *disconn = event_data;
		ESP_LOGI(TAG, "station got disconnected reason=%d", disconn->reason);
		if (false) {
			ESP_LOGI(TAG, "station roaming, do nothing");
		} else {
        	ESP_LOGI(TAG, "sta disconnect, reconnect...");
            s_retry_num++;
		}
    } else {
		esp_wifi_disconnect();
        ESP_LOGI(TAG, "sta disconnect");
    }
    xEventGroupClearBits(wifi_event_group, CONNECTED_BIT);
    xEventGroupSetBits(wifi_event_group, DISCONNECTED_BIT);
    connected = 0;
	esp_wifi_connect();
}

void initialise_wifi(void)
{
    esp_log_level_set("wifi", ESP_LOG_WARN);
    static bool initialized = false;
    uint8_t mac[6] = MAC_ADDR_STA;
    wifi_config_t wifi_config =
	{
        .sta = {
            .ssid = EXAMPLE_ESP_WIFI_SSID,
            .password = EXAMPLE_ESP_WIFI_PASS,
			.scan_method = WIFI_ALL_CHANNEL_SCAN,
			.channel = PRIMARY_CHANNEL,
			.sort_method = WIFI_CONNECT_AP_BY_SIGNAL
        },
    };

    if (initialized) {
        return;
    }
    ESP_ERROR_CHECK(esp_netif_init());
    wifi_event_group = xEventGroupCreate();
    ESP_ERROR_CHECK( esp_event_loop_create_default() );
    //netif_ap = esp_netif_create_default_wifi_ap();
    //assert(netif_ap);
    netif_sta = esp_netif_create_default_wifi_sta();
    assert(netif_sta);

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	ESP_LOGI(TAG, "WIFI_INIT_CONFIG_DEFAULT DONE");
	cfg.csi_enable = 1;
	//cfg.rx_ba_win = 2;
	//cfg.ampdu_tx_enable = 0;
	//cfg.ampdu_rx_enable = 0;
	//cfg.amsdu_tx_enable = 0;

	ESP_LOGI(TAG, "Starting esp_wifi_init");
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                    WIFI_EVENT_STA_START,
                    &start_handler,
                    NULL,
                    NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                    WIFI_EVENT_STA_CONNECTED,
                    &connect_handler,
                    NULL,
                    NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT,
                    WIFI_EVENT_STA_DISCONNECTED,
                    &disconnect_handler,
                    NULL,
                    NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT,
                    IP_EVENT_STA_GOT_IP,
                    &got_ip_handler,
                    NULL,
                    NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM) );
	ESP_LOGI(TAG, "Starting esp_wifi_set_mode");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA) );
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_STA, &wifi_config) );
    ESP_ERROR_CHECK(esp_wifi_set_protocol(ESP_IF_WIFI_STA, WIFI_PROTOCOL_11B|WIFI_PROTOCOL_11G|WIFI_PROTOCOL_11N));
    ESP_ERROR_CHECK(esp_wifi_set_mac(ESP_IF_WIFI_STA, mac));
    //choose rate
    //esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_MCS0_LGI);  
	ESP_LOGI(TAG, "Starting esp_wifi_start");
    ESP_ERROR_CHECK(esp_wifi_start() );

    //set wifi chanel
    uint8_t primary = PRIMARY_CHANNEL;
    ESP_ERROR_CHECK(esp_wifi_set_channel(primary, WIFI_SECOND_CHAN_NONE));
    
    //Close wifi power saving mode
    esp_wifi_set_ps(WIFI_PS_NONE);
    initialized = true;
}



/*
 * Catches CSI preambles, prints sender and CSI content
 */
void print_csi(wifi_csi_info_t received, int diff)
{
    //while(can_print == 0){}
    //can_print = 0;
    //printf("diff = %d\n", diff);
    for(int j = 0; j < diff; j++) {
	//打印观测控制信息
		//printf("wifi_pkt_rx_ctrl: rssi:%d rate:%d sig_mode:%d mcs:%d cwb:%d aggregation:%d stbc:%d fec_coding:%d sgi:%d noise_floor:%d ampdu_cnt:%d channel:%d secondary_channel:%d 				timestamp:%d ant:%d sig_len:%d rx_state:%d\n", received.rx_ctrl.rssi, received.rx_ctrl.rate, received.rx_ctrl.sig_mode, received.rx_ctrl.mcs, received.rx_ctrl.cwb, 				received.rx_ctrl.aggregation, received.rx_ctrl.stbc, received.rx_ctrl.fec_coding, received.rx_ctrl.sgi, received.rx_ctrl.noise_floor, received.rx_ctrl.ampdu_cnt, 					received.rx_ctrl.channel, received.rx_ctrl.secondary_channel, received.rx_ctrl.timestamp, received.rx_ctrl.ant, received.rx_ctrl.sig_len, received.rx_ctrl.rx_state);

		// printf("serial_num:,%d,%d,%d,%d,", serial_num_pre, rssi_pre, received.rx_ctrl.noise_floor, received.rx_ctrl.sig_mode);

	 	for(int i = 0; i < 128; i += 2)
		{
			int16_t imag = csi_buf_pre[i];
			int16_t real = csi_buf_pre[i+1];
			// printf("%d,%d,", real, imag);
			csi_buf_pre[i] = *(received.buf + i);
			csi_buf_pre[i+1] = *(received.buf + i + 1);
			rssi_pre = received.rx_ctrl.rssi;
            if(j == diff - 1)
            {
                csi_postback[4+i] = csi_buf_pre[i];
                csi_postback[5+i] = csi_buf_pre[i+1];
            }

		}
		// printf("\n");
		serial_num_pre++;
    }
    csi_postback[0] = serial_num_pre;
    csi_postback[1] = received.rx_ctrl.rssi;
    csi_postback[2] = received.rx_ctrl.noise_floor;
    csi_postback[3] = received.rx_ctrl.sig_mode;
    //can_print = 1;

}

void receive_csi_cb(void *ctx, wifi_csi_info_t *data)
{
    // printf("Go to CSI callback!!!\n");
	wifi_csi_info_t received = data[0];

	char senddMacChr[LEN_MAC_ADDR] = {0}; // Sender
	sprintf(senddMacChr, "%02X:%02X:%02X:%02X:%02X:%02X", received.mac[0], received.mac[1], received.mac[2], received.mac[3], received.mac[4], received.mac[5]);
    if(strcmp(senddMacChr, MAC_ADDR_AP1) == 0 || strcmp(senddMacChr, MAC_ADDR_AP2) == 0)
    {
        // printf("senddMacChr, %s\n", senddMacChr);
        int diff = serial_num + (~serial_num_pre + 1);
        if (diff == 0) {
            csi_postback[0] = serial_num_pre;
            csi_postback[1] = received.rx_ctrl.rssi;
            csi_postback[2] = received.rx_ctrl.noise_floor;
            csi_postback[3] = received.rx_ctrl.sig_mode;
            for(int i = 0; i < 128; i += 2)
            {
                csi_buf_pre[i] = *(received.buf + i);
                csi_buf_pre[i+1] = *(received.buf + i + 1);
                csi_postback[4+i] = csi_buf_pre[i];
                csi_postback[5+i] = csi_buf_pre[i+1];
            }
          //printf("Update csi_buf_pre, serial_num:%d\n", serial_num);
        } else if (diff >= 1) {
            print_csi(received, diff);
        } else {
            print_csi(received, 1);
        }
	} else {
        //printf("receive_csi_cb:received and dropped from %s\n", senddMacChr);
	}
}

static void udp_client_task_INFO(void *pvParameters)
{
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    char buffer_info[BUF_SIZE] = "none";  // 存储待发送的CSI 
    static const char *payload = "STA post CSI back";


    struct sockaddr_in dest_addr;
    dest_addr.sin_addr.s_addr = inet_addr(HOST_IP_ADDR);
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_port = htons(PORT2);              // 端口号4444
	addr_family = AF_INET;
	ip_protocol = IPPROTO_IP;
    inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);


    int sock_info = socket(addr_family, SOCK_DGRAM, ip_protocol);
    if (sock_info < 0)
	{
		ESP_LOGE(TAG2, "Unable to create sock_csi: errno %d", errno);
	}
	ESP_LOGI(TAG2, "sock_csi created, sending to %s:%d", HOST_IP_ADDR, PORT2);
			

	while(1)
	{
        {
            struct sockaddr_in source_addr2;
            socklen_t socklen2 = sizeof(source_addr2);				         
            uint8_t databuff[132*2]={0};                   
            memcpy(databuff, csi_postback, sizeof(csi_postback));  
            // printf("connected = %d\n", connected);
            if(connected == 1)     
            {
                int len_info = sendto(sock_info, databuff, sizeof(databuff), 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
                if (len_info >= 0 ) 
                {
                    printf("Send CSI to AP!\n");
                    printf("serial_STA:,%d,%d,%d,%d,",csi_postback[0], csi_postback[1],csi_postback[2],csi_postback[3]);

                    for(int i = 4; i < 132; i +=2)
                    {
                        int16_t imag = csi_postback[i];
                        int16_t real = csi_postback[i+1];
                        // printf("%d,%d,", real, imag);
                        // printf("%d,%d,", imag, real);
                    }
                    // printf("\n\n");
                }
                else if (len_info < 0) 
                {
                    ESP_LOGE(TAG, "STA:sock_info send CSI failed: errno %d", errno);
                }
            }        
            memset(databuff, 0, sizeof(databuff));
                           
            vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds
            
        }
        
      
    }
}

static void udp_client_task_CSI(void *pvParameters)
{
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    // char buffer_info[BUF_SIZE] = "none";  // 存储待发送的CSI 
    // static const char *payload = "STA post CSI back";

	// dest_addr：AP地址（IP+端口号）
	// source_addr：STA地址（IP+端口号）
    /* Configure parameters of an UART driver,
     * communication pins and install the driver */
    
	{
		struct sockaddr_in dest_addr;
		dest_addr.sin_addr.s_addr = inet_addr(HOST_IP_ADDR);
		dest_addr.sin_family = AF_INET;
		dest_addr.sin_port = htons(PORT);                // 端口号3333
		addr_family = AF_INET;
		ip_protocol = IPPROTO_IP;
		inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);

          

		int sock_csi = socket(addr_family, SOCK_DGRAM, ip_protocol);
		if (sock_csi < 0)
		{
		    ESP_LOGE(TAG, "Unable to create sock_csi: errno %d", errno);
		    
		}
		ESP_LOGI(TAG, "sock_csi created, sending to %s:%d", HOST_IP_ADDR, PORT);

          
			

		while(1)
		{
            {
                // 先发送两条消息让AP获得STA的地址
                int err = sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
                if (err < 0)
                {
                    ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
                    continue;
                }
                // printf("send a data %d!\n", serial_num);
                can_print = 0;
                struct sockaddr_in source_addr;
                socklen_t socklen = sizeof(source_addr);
                int len = recvfrom(sock_csi, &rx_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, &socklen);  // 阻塞接收
                if (len < 0) {
                    //ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
                    continue;;
                } else 
                {	
                    serial_num = rx_num;
                    // printf("Got a response %d!\n", serial_num);
                }
                can_print = 1;
                vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds
                
            }
                

				
		}
        
       
    }
}

/*
 * Connects to the UDP server on the other ESP32 and repeatedly sends UDP packets,
 * so that the server responds with packets containing CSI preambles
 */
static void udp_client_task_csi(void *pvParameters)
{
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    char buffer_info[BUF_SIZE] = "none";  // 存储待发送的CSI 
    static const char *payload = "STA post CSI back";

	// dest_addr：AP地址（IP+端口号）
	// source_addr：STA地址（IP+端口号）
    /* Configure parameters of an UART driver,
     * communication pins and install the driver */
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
    };
    uart_driver_install(EX_UART_NUM, UART_BUF_SIZE * 2, 0, 0, NULL, 0);
    uart_param_config(EX_UART_NUM, &uart_config);
    uart_set_pin(EX_UART_NUM, ECHO_TXD, ECHO_RXD, ECHO_RTS, ECHO_CTS);
    
    
    while (1)
	{
		    struct sockaddr_in dest_addr;
		    dest_addr.sin_addr.s_addr = inet_addr(HOST_IP_ADDR);
		    dest_addr.sin_family = AF_INET;
		    dest_addr.sin_port = htons(PORT);                // 端口号3333
		    addr_family = AF_INET;
		    ip_protocol = IPPROTO_IP;
		    inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);

            struct sockaddr_in dest_addr2;
            dest_addr2.sin_addr.s_addr = inet_addr(HOST_IP_ADDR);
            dest_addr2.sin_family = AF_INET;
            dest_addr2.sin_port = htons(PORT2);              // 端口号4444
		    addr_family = AF_INET;
		    ip_protocol = IPPROTO_IP;
            inet_ntoa_r(dest_addr2.sin_addr, addr_str, sizeof(addr_str) - 1);

		    int sock_csi = socket(addr_family, SOCK_DGRAM, ip_protocol);
		    if (sock_csi < 0)
			{
		        ESP_LOGE(TAG, "Unable to create sock_csi: errno %d", errno);
		        break;
		    }
		    ESP_LOGI(TAG, "sock_csi created, sending to %s:%d", HOST_IP_ADDR, PORT);

            int sock_info = socket(addr_family, SOCK_DGRAM, ip_protocol);
            if (sock_info < 0)
			{
		        ESP_LOGE(TAG2, "Unable to create sock_csi: errno %d", errno);
		        break;
		    }
		    ESP_LOGI(TAG2, "sock_csi created, sending to %s:%d", HOST_IP_ADDR, PORT2);
			
			// ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(&receive_csi_cb, NULL));

			while(1)
			{
                // 先发送两条消息让AP获得STA的地址
		        int err = sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
                int err2 = sendto(sock_info, payload, sizeof(uint32_t), 0, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
		        if (err < 0)
				{
		            ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
		            break;
		        }
				vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds

				while(1)
				{
                    can_print = 0;
				    struct sockaddr_in source_addr;
				    socklen_t socklen = sizeof(source_addr);
				    int len = recvfrom(sock_csi, &rx_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, &socklen);  // 阻塞接收
				    if (len < 0) {
				        //ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
				        break;
				    } else {	
				        serial_num = rx_num;
						//printf("Got a response !\n");
				    }
				    can_print = 1;

                    struct sockaddr_in source_addr2;
                    socklen_t socklen2 = sizeof(source_addr2);
				    
                    // char* figure = NULL;
                    // figure = malloc(UART_BUF_SIZE);
                    // // 读串口
                    // int uart_len = uart_read_bytes(EX_UART_NUM, figure, UART_BUF_SIZE + 1, 20 / portTICK_RATE_MS);
                    
				    //时刻准备发送CSI数据
				 	//strcpy(buffer_info, csi_postback);
                    uint8_t databuff[132*2]={0}; 
                    // uint8_t databuff[1024+132*2]={0}; 
                    // uint8_t* databuff = malloc(1024+512); 
                    // char figure[] = "this is a picture !this is a picture !this is a picture !this is a picture !this is a picture !this is a picture !";

                    // for(int i = 0; i < 132; i++)
		            // {
                    //     csi_postback[i] = i;
			            
		            // }

                    memcpy(databuff, csi_postback, sizeof(csi_postback));
                    // if(uart_len > 0)
                    // {
                    //     figure[uart_len]='\0';
                    //     printf("receiced:  %s\n", figure);
                    //     memcpy(databuff + sizeof(csi_postback), figure, strlen(figure));
                    // }
                    // else
                    // {
                    //     printf("uart_len:  %d\n", uart_len);
                    //     memcpy(databuff + sizeof(csi_postback), "{}", strlen("{}"));
                    // }
                    // free(figure);
                    int len_info = sendto(sock_info, databuff, sizeof(databuff), 0, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
                    memset(databuff, 0, sizeof(databuff));
                    // int len_info = sendto(sock_info, csi_postback, sizeof(csi_postback), 0, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
                    
                
				    // int len_info = sendto(sock_info, csi_postback, sizeof(csi_postback), 0, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
				 	// 如果发送成功
                    if (len_info >= 0 ) {
                        // printf("Send CSI to AP!\n");
                        // printf("serial_STA:,%d,%d,%d,%d,",csi_postback[0], csi_postback[1],csi_postback[2],csi_postback[3]);

	 	                for(int i = 4; i < 132; i +=2)
		                {
                            int16_t imag = csi_postback[i];
			                int16_t real = csi_postback[i+1];
			                // printf("%d,%d,", real, imag);
                            // printf("%d,%d,", imag, real);
		                }
		                // printf("\n\n");
				    } else if (len_info < 0) {
				    	ESP_LOGE(TAG, "STA:sock_info send CSI failed: errno %d", errno);
				    }
                    // free(databuff);
                    // int len_info = sendto(sock_info, figure, strlen(figure), 0, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
                    vTaskDelay(1);

				}
			}
        if (sock_csi != -1) {
            ESP_LOGE(TAG, "Shutting down sock_csi and restarting...");
            shutdown(sock_csi, 0);
            close(sock_csi);
        }
        if (sock_info != -1) {
            ESP_LOGE(TAG2, "Shutting down sock_info and restarting...");
            shutdown(sock_info, 0);
            close(sock_info);
        }
    }
}

/*
 * Connects to the WiFi AP on the other ESP32
 */
void wifi_init_sta(void)
{
	ESP_LOGI(TAG, "Entering wifi_init_sta");
	initialise_wifi();  

	wifi_promiscuous_filter_t filer_promi;
	wifi_promiscuous_filter_t filer_promi_ctrl;

	uint32_t filter_promi_field = (0xFFFFFF84);
	uint32_t filter_promi_ctrl_field = (0x00000000);
	uint32_t filter_event=WIFI_EVENT_MASK_ALL;

	filer_promi.filter_mask = filter_promi_field;
	filer_promi_ctrl.filter_mask = filter_promi_ctrl_field;

	esp_wifi_set_promiscuous_filter(&filer_promi);
	esp_wifi_set_event_mask(filter_event);
	esp_wifi_set_promiscuous_ctrl_filter(&filer_promi_ctrl);

	ESP_ERROR_CHECK(esp_wifi_set_promiscuous(false));

	ESP_ERROR_CHECK(esp_wifi_set_csi(1));
	// Set CSI configuration to whatever suits you best
	wifi_csi_config_t configuration_csi;
	configuration_csi.lltf_en = 1;
	configuration_csi.htltf_en = 1;
	configuration_csi.stbc_htltf2_en = 1;
	configuration_csi.ltf_merge_en = 1;
	configuration_csi.channel_filter_en = 1;
	configuration_csi.manu_scale = 0;
	//configuration_csi.shift = 0;

	ESP_ERROR_CHECK(esp_wifi_set_csi_config(&configuration_csi));
	ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(&receive_csi_cb, NULL));

    ESP_LOGI(TAG, "wifi_init_sta finished.");
    ESP_LOGI(TAG, "connect to ap SSID:%s password:%s", EXAMPLE_ESP_WIFI_SSID, EXAMPLE_ESP_WIFI_PASS);

    // Choose rate
    //esp_err_t esp_wifi_internal_set_fix_rate(wifi_interface_t ifx, bool en, wifi_phy_rate_t rate);

	// udp_client_task1();
}

// 将字符串 src 使用指定的分隔符 separator 进行拆分，并将拆分后的子字符串存储在字符串指针数组 dest 中
void split(char *src, const char *separator, char **dest)
{
	char *pNext;
	int count = 0;
	if (src == NULL || strlen(src) == 0) //如果传入的地址为空或长度为0，直接终止
		return;
	if (separator == NULL || strlen(separator) == 0) //如未指定分割的字符串，直接终止
		return;
	pNext = (char *)strtok(src, separator); //必须使用(char *)进行强制类型转换(虽然不写有的编译器中不会出现指针错误)
	while (pNext != NULL) {
		*dest++ = pNext;
		++count;
		pNext = (char *)strtok(NULL, separator);  //必须使用(char *)进行强制类型转换
		if (count == 2) {
			continue;
		}
	}
}

static void do_TCP_retransmit(const int sock){
    char rx_buffer[UART_BUF_SIZE];
    char tx_buffer[UART_BUF_SIZE];
    char host_ip[] = HOST_IP_ADDR;
    while (1) {

        char* figure = NULL;
        figure = malloc(UART_BUF_SIZE);
        // 读串口
        int uart_len = uart_read_bytes(EX_UART_NUM, figure, UART_BUF_SIZE + 1, 100 / portTICK_RATE_MS);
                    
		if(uart_len > 0)
        {
            figure[uart_len]='\0';
            printf("uart receiced:  %s\n", figure);
            memcpy(tx_buffer, figure, UART_BUF_SIZE);
            int err = send(sock, tx_buffer, strlen(tx_buffer), 0);
            if (err < 0) {
                ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
                break;
            }
        }
        else
        {
            printf("uart_len:  %d\n", uart_len);
        }
        free(figure);
                

        

        // int len = recv(sock, rx_buffer, sizeof(rx_buffer) - 1, 0);
        // // Error occurred during receiving
        // if (len < 0) {
        //     ESP_LOGE(TAG, "recv failed: errno %d", errno);
        //     break;
        // }
        // // Data received
        // else{
        //     rx_buffer[len] = 0; // Null-terminate whatever we received and treat like a string        
        //     ESP_LOGI(TAG, "Received %d bytes from %s:", len, host_ip);
        //     ESP_LOGI(TAG, "%s", rx_buffer);
        // }

        // vTaskDelay(2000 / portTICK_PERIOD_MS);
        vTaskDelay(1);
    }
}
static void tcp_client_task(void *pvParameters)
{
    char host_ip[] = HOST_IP_ADDR;
    int addr_family = 0;
    int ip_protocol = 0;

    while (1) {
#if defined(CONFIG_EXAMPLE_IPV4)
        struct sockaddr_in dest_addr;
        dest_addr.sin_addr.s_addr = inet_addr(host_ip);
        dest_addr.sin_family = AF_INET;
        dest_addr.sin_port = htons(TCP_PORT);
        addr_family = AF_INET;
        ip_protocol = IPPROTO_IP;
#elif defined(CONFIG_EXAMPLE_IPV6)
        struct sockaddr_in6 dest_addr = { 0 };
        inet6_aton(host_ip, &dest_addr.sin6_addr);
        dest_addr.sin6_family = AF_INET6;
        dest_addr.sin6_port = htons(PORT);
        dest_addr.sin6_scope_id = esp_netif_get_netif_impl_index(EXAMPLE_INTERFACE);
        addr_family = AF_INET6;
        ip_protocol = IPPROTO_IPV6;
#elif defined(CONFIG_EXAMPLE_SOCKET_IP_INPUT_STDIN)
        struct sockaddr_storage dest_addr = { 0 };
        ESP_ERROR_CHECK(get_addr_from_stdin(PORT, SOCK_STREAM, &ip_protocol, &addr_family, &dest_addr));
#endif
        int sock =  socket(addr_family, SOCK_STREAM, ip_protocol);
        if (sock < 0) {
            ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
            break;
        }
        ESP_LOGI(TAG, "Socket created, connecting to %s:%d", host_ip, TCP_PORT);
        while(1)
        {
            if(connected == 1)
            {
                int err = connect(sock, (struct sockaddr *)&dest_addr, sizeof(struct sockaddr_in6));
                if (err != 0) {
                    ESP_LOGE(TAG, "Socket unable to connect: errno %d", errno);
                }
                else
                    break;
            }
            
            vTaskDelay(1);

        }
        
        ESP_LOGI(TAG, "Successfully connected");

        do_TCP_retransmit(sock);

        if (sock != -1) {
            ESP_LOGE(TAG, "Shutting down socket and restarting...");
            shutdown(sock, 0);
            close(sock);
        }
    }
    vTaskDelete(NULL);
}

static void do_UDP_retransmit(const int sock, struct sockaddr_in* dest_addr){
    char rx_buffer[128];
    char tx_buffer[128] = "Message from ESP32 by UDP";
    char host_ip[] = HOST_IP_ADDR;
    while (1) {
        int err = sendto(sock, tx_buffer, strlen(tx_buffer), 0, (struct sockaddr*)dest_addr, sizeof(*dest_addr));
        if (err < 0) {
            ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
            break;
        }
        ESP_LOGI(TAG, "Message sent");

        struct sockaddr_storage source_addr; // Large enough for both IPv4 or IPv6
        socklen_t socklen = sizeof(source_addr);
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer) - 1, 0, (struct sockaddr *)&source_addr, &socklen);

        // Error occurred during receiving
        if (len < 0) {
            ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
            break;
        }
        // Data received
        else {
            rx_buffer[len] = 0; // Null-terminate whatever we received and treat like a string
            ESP_LOGI(TAG, "Received %d bytes from %s:", len, host_ip);
            ESP_LOGI(TAG, "%s", rx_buffer);
            if (strncmp(rx_buffer, "OK: ", 4) == 0) {
                ESP_LOGI(TAG, "Received expected message, reconnecting");
                break;
            }
        }

        vTaskDelay(2000 / portTICK_PERIOD_MS);
        }
}
static void udp_client_task(void *pvParameters)
{
    
    int addr_family = 0;
    int ip_protocol = 0;

    while (1) {

#if defined(CONFIG_EXAMPLE_IPV4)
        struct sockaddr_in dest_addr;
        dest_addr.sin_addr.s_addr = inet_addr(HOST_IP_ADDR);
        dest_addr.sin_family = AF_INET;
        dest_addr.sin_port = htons(UDP_PORT);
        addr_family = AF_INET;
        ip_protocol = IPPROTO_IP;
#elif defined(CONFIG_EXAMPLE_IPV6)
        struct sockaddr_in6 dest_addr = { 0 };
        inet6_aton(HOST_IP_ADDR, &dest_addr.sin6_addr);
        dest_addr.sin6_family = AF_INET6;
        dest_addr.sin6_port = htons(PORT);
        dest_addr.sin6_scope_id = esp_netif_get_netif_impl_index(EXAMPLE_INTERFACE);
        addr_family = AF_INET6;
        ip_protocol = IPPROTO_IPV6;
#elif defined(CONFIG_EXAMPLE_SOCKET_IP_INPUT_STDIN)
        struct sockaddr_storage dest_addr = { 0 };
        ESP_ERROR_CHECK(get_addr_from_stdin(PORT, SOCK_DGRAM, &ip_protocol, &addr_family, &dest_addr));
#endif

        int sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
        if (sock < 0) {
            ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
            break;
        }
        ESP_LOGI(TAG, "Socket created, sending to %s:%d", HOST_IP_ADDR, UDP_PORT);

        do_UDP_retransmit(sock, &dest_addr);
        

        if (sock != -1) {
            ESP_LOGE(TAG, "Shutting down socket and restarting...");
            shutdown(sock, 0);
            close(sock);
        }
    }
    vTaskDelete(NULL);
}

void uart_init()
{
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_APB,
    };
    uart_driver_install(EX_UART_NUM, UART_BUF_SIZE * 2, 0, 0, NULL, 0);
    uart_param_config(EX_UART_NUM, &uart_config);
    uart_set_pin(EX_UART_NUM, ECHO_TXD, ECHO_RXD, ECHO_RTS, ECHO_CTS);
}
void app_main(void)
{
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
	{
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    uart_init();
	// uart_init_c();

    ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");
    wifi_init_sta();
    xTaskCreate(tcp_client_task, "tcp_client_task", 4096, NULL, 5, NULL);
    xTaskCreate(udp_client_task_CSI, "udp_client_task_csi", 4096, NULL, 6, NULL);
    xTaskCreate(udp_client_task_INFO, "udp_client_task_csi", 4096, NULL, 5, NULL);
    // xTaskCreate(udp_client_task_csi, "udp_client_task_csi", 4096, NULL, 5, NULL);

    // xTaskCreate(udp_client_task, "udp_client", 4096, NULL, 5, NULL);

}


