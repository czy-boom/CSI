/* WiFi AP / UDP server who responds with packets containing CSI preambles

   This example code is in the Public Domain (or CC0 licensed, at your option.)

   Unless required by applicable law or agreed to in writing, this
   software is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR
   CONDITIONS OF ANY KIND, either express or implied.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/param.h>
#include <sys/time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "tcpip_adapter.h"
#include "protocol_examples_common.h"
#include "lwip/err.h"
#include "lwip/sockets.h"
#include "lwip/sys.h"
#include <lwip/netdb.h>
#include "structures.h"
#include "math.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "scan.h"
#include "cJSON.h"

#define EX_UART_NUM UART_NUM_0
#define PATTERN_CHR_NUM    (3)         /*!< Set the number of consecutive and identical characters received by receiver which defines a UART pattern*/
#define BUF_SIZE (132)
#define RD_BUF_SIZE (BUF_SIZE)
#define UART_BUF_SIZE (2048) 

#define TCP_PORT                         3000
#define UDP_PORT                         4000

#define CONFIG_EXAMPLE_IPV4

struct timeval start,end;  
uint32_t serial_num = 0; //serial number of csi_recv
static const char *TAG = "wifi softAP";
static const char *TAG2 = "socket_info"; 
//static const char *payload = "Message from ESP32 ";
static bool can_print = 1;
// static int s_retry_num = 0;
// static QueueHandle_t uart0_queue;
// static int serial_num_sync_flag = 0;
static bool ack_flag = 1;
int32_t AP_csi[BUF_SIZE];
int32_t STA_csi[BUF_SIZE];

// static char csi_data[BUF_SIZE] = "none";

static void wifi_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data)
{
    if (event_id == WIFI_EVENT_AP_STACONNECTED)
	{
		ESP_LOGI(TAG, "Someone wants to connect!");
        wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" join, AID=%d", MAC2STR(event->mac), event->aid);
		
       
	} else if (event_id == WIFI_EVENT_AP_STADISCONNECTED) {
		ESP_LOGI(TAG, "Someone disconnected...");
        wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
        ESP_LOGI(TAG, "station "MACSTR" leave, AID=%d", MAC2STR(event->mac), event->aid);
        // esp_restart();
    }
}

void print_rx_ctrl_and_csi(wifi_csi_info_t received)
{
	int8_t* my_ptr = received.buf;

	// printf("serial_num_AP:,%d,%d,%d,%d,", serial_num - 1, received.rx_ctrl.rssi, received.rx_ctrl.noise_floor, received.rx_ctrl.rx_state);
	// for(int i = 0; i < 128; i+=2)
	// {
	// 	int32_t imag = (int32_t)my_ptr[i];
	// 	int32_t real = (int32_t)my_ptr[i+1];
	// 	printf("%d,%d,", real, imag);
	// }
	// printf("\n");	
    AP_csi[0] = serial_num - 1;
    AP_csi[1] = received.rx_ctrl.rssi;
    AP_csi[2] = received.rx_ctrl.noise_floor;
    AP_csi[3] = received.rx_ctrl.rx_state;
    for(int i = 0; i < BUF_SIZE-4; i++)
    {
        AP_csi[i+4]=(int32_t)my_ptr[i];
    }
    
}

// 打印当前数据，序列号serial_num - 1
void receive_csi_cb(void *ctx, wifi_csi_info_t *data)
{
	// printf("Go to CSI callback!!!\n");
	wifi_csi_info_t received = data[0];
	char senddMacChr[LEN_MAC_ADDR] = {0}; // Sender
	sprintf(senddMacChr, "%02X:%02X:%02X:%02X:%02X:%02X",
		received.mac[0], received.mac[1], received.mac[2], received.mac[3], received.mac[4], received.mac[5]);
	
	if (strcmp(senddMacChr, MAC_ADDR_STA) == 0) {
            
            // printf("senddMacChr, %s\n", senddMacChr);
			while(can_print == 0){}
			can_print = 0;
			if (ack_flag == 0) {
				print_rx_ctrl_and_csi(received);
			}
			ack_flag = 1;
			can_print = 1;

	} else {
        //printf("receive_csi_cb:receiv00ed and dropped from %s\n", senddMacChr);
	}
}

static void udp_server_task_csi_comm(void *pvParameters)
{
    csi_socket_fd fd = *(csi_socket_fd *)pvParameters;
    int sock_csi = fd.sock_csi;
    int sock_info = fd.sock_info;
    printf("sock_csi,sock_info  %d %d \n", sock_csi,sock_info);
    uint32_t rx_num;
    char rx_buffer[BUF_SIZE];                         // 接收数据的缓冲区
	int16_t buffer_csi[BUF_SIZE];  

	// int32_t temp = -1;                       

    // static const char *payload = "Message from AP";
    
    while(1)
    {
        //ESP_LOGI(TAG, "Waiting for data");
        struct sockaddr_in6 source_addr;
        socklen_t socklen = sizeof(source_addr);
        // 这里的两个receive是为了确定发送方（STA）的具体地址
        int len = recvfrom(sock_csi, &rx_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, &socklen);
        struct sockaddr_in6 source_addr2;
        socklen_t socklen2 = sizeof(source_addr2);    
        int recv_len = recvfrom(sock_info, rx_buffer, sizeof(rx_buffer) - 1, 0, (struct sockaddr *)&source_addr2, &socklen2);
        
        if (len < 0) {
            ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
            continue;
            vTaskDelay(1);
        } else {
            vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS);          // 延时50ms
            while(1)
            {
                if (ack_flag == 1) {
                    serial_num++;
                    if(serial_num == 32768)
                    {
                        serial_num = 0;
                    }
                }
                ack_flag = 0;
                // 阻塞直到发送完成
                int err = sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
                
                if (err < 0) {
                    ESP_LOGE(TAG, "sock_csi:Error occurred during sending: errno %d", errno);
                    continue;
                } else {				        	
                    //gettimeofday(&start, NULL ); 
                    
                }
                //时刻准备接收CSI数据
                
                // char* jsonstr = "{\"username\":\"admin\",\"pwd\":123456}";
                // uint8_t databuff[1024+132*2] = {0}; //1024-132*2
                uint8_t databuff[132*2] = {0}; //1024-132*2
                // uint8_t* databuff = malloc(1024+512); 
                int len = recvfrom(sock_info, databuff, sizeof(databuff), 0, (struct sockaddr *)&source_addr2, &socklen2);
                
                if (len > 0)//接收到数据
                {
                    // printf("%d	:ssss\n",i++);
                    memcpy(buffer_csi, databuff, sizeof(buffer_csi));
                    // char* picture = (char *)(databuff+sizeof(buffer_csi));
                
                    // printf(picture);
                    // cJSON* picture_json = cJSON_Parse(picture);
                    
                    // char* p = cJSON_PrintUnformatted(picture_json);
                    // printf(p);
                    // printf("\n");
                    // free(p);
                    for(int i = 0; i < sizeof(buffer_csi)/sizeof(buffer_csi[0]); i++)
                    {
                        STA_csi[i] = buffer_csi[i];
                        // printf("%d	",STA_csi[i]);
                    }
                    {						
                        cJSON* root   =  cJSON_CreateObject();
                        cJSON* STA_csiArray = cJSON_CreateIntArray(STA_csi,sizeof(STA_csi)/sizeof(STA_csi[0]));  
                        cJSON* AP_csiArray = cJSON_CreateIntArray(AP_csi,sizeof(AP_csi)/sizeof(AP_csi[0])); 
                                                        
                        cJSON_AddItemToObject(root, "AP_csiArray", AP_csiArray);
                        cJSON_AddItemToObject(root, "STA_csiArray", STA_csiArray);
                        // cJSON_AddItemToObject(root, "picture", picture_json);
                
                        char* json_ptr = cJSON_PrintUnformatted(root);
                        printf("%s\n",json_ptr);
                        cJSON_Delete(root);  
                        free(json_ptr);
                    }
                    memset(databuff,0,sizeof(databuff));
                    
                    // vTaskDelay(20*INTERVAL_TIME / portTICK_PERIOD_MS); 
                
                
                } 
                else 
                {
                    ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
                }
                vTaskDelay(1);
                // vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds
                // int err2 = recvfrom(sock_info, buffer_csi, sizeof(buffer_csi), 0, (struct sockaddr *)&source_addr2, &socklen2);
                // // 检查接收是否成功
                // if (err2 >= 0) {
                // 	if( temp == buffer_csi[0]){
                // 		// 重传帧不打印
                // 	}
                // 	else{
                // 		printf("Receive CSI from STA!!!\n");
                // 		printf("serial_num_STA:,%d,%d,%d,%d,",buffer_csi[0], buffer_csi[1], buffer_csi[2], buffer_csi[3]);
                // 		for(int i = 4; i < 132; i +=2)
                // 		{
                //     		int16_t imag = buffer_csi[i];
                //     		int16_t real = buffer_csi[i+1];
                //     		printf("%d,%d,", real, imag);
                // 		}
                // 		printf("\n\n");
                // 		temp = buffer_csi[0];
        
                // 		vTaskDelay(100*INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds
                // 	}
                
                // } else {
                // 	ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
                // }
                
            }
        }
    }   
    vTaskDelete(NULL);
}

/*
 * Setting up a UDP server
 */
static void udp_server_task_csi_test(void *pvParameters)
{
    
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    char rx_buffer[BUF_SIZE];                         // 接收数据的缓冲区
	int16_t buffer_csi[BUF_SIZE];  

	// int32_t temp = -1;                       

    // static const char *payload = "Message from AP";

	// dest_addr：AP地址（IP+端口号）
	// source_addr：STA地址（IP+端口号）
	struct sockaddr_in dest_addr;
	dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	dest_addr.sin_family = AF_INET;
	dest_addr.sin_port = htons(PORT);                  // UDP端口号3333
	addr_family = AF_INET;
	ip_protocol = IPPROTO_IP;
	inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);  // 将主机的IP地址转换为字符串形式，并存储在 addr_str 中

  	struct sockaddr_in dest_addr2;
	dest_addr2.sin_addr.s_addr = htonl(INADDR_ANY);
	dest_addr2.sin_family = AF_INET;
	dest_addr2.sin_port = htons(PORT2);                // UDP端口号4444
	addr_family = AF_INET;
	ip_protocol = IPPROTO_IP;
	inet_ntoa_r(dest_addr2.sin_addr, addr_str, sizeof(addr_str) - 1);           

    int sock_csi = -1;
    int sock_info = -1;

    while ((sock_csi = socket(addr_family, SOCK_DGRAM, ip_protocol))<0)
	{
        ESP_LOGE(TAG, "Unable to create sock_csi: errno %d", errno);   
    }
	ESP_LOGI(TAG, "sock_csi created");

    while ((sock_info = socket(addr_family, SOCK_DGRAM, ip_protocol))<0)
    {
        ESP_LOGE(TAG2, "Unable to create sock_info: errno %d", errno);
    }
    ESP_LOGI(TAG2, "sock_info created");


    while((bind(sock_csi, (struct sockaddr *)&dest_addr, sizeof(dest_addr)))<0)
    {
        ESP_LOGE(TAG, "sock_csi unable to bind: errno %d", errno);
    }
    ESP_LOGI(TAG, "sock_csi bound, port %d", PORT);
		    
    while((bind(sock_info, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2)))<0)
    {
        ESP_LOGE(TAG2, "sock_info unable to bind: errno %d", errno);
    }
    ESP_LOGI(TAG2, "sock_info bound, port %d", PORT2);

    // int flags = fcntl(sock_info, F_GETFL, 0);        //获取文件的flags值。
    // fcntl(sock_info, F_SETFL, flags | O_NONBLOCK);   //设置成非阻塞模式；

    // flags = fcntl(sock_csi, F_GETFL, 0);        //获取文件的flags值。
    // fcntl(sock_csi, F_SETFL, flags | O_NONBLOCK);   //设置成非阻塞模式；

    while(1)
			{
                //ESP_LOGI(TAG, "Waiting for data");
		        struct sockaddr_in6 source_addr;
		        socklen_t socklen = sizeof(source_addr);
				// 这里的两个receive是为了确定发送方（STA）的具体地址
		        int len = recvfrom(sock_csi, &rx_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, &socklen);
		        struct sockaddr_in6 source_addr2;
		        socklen_t socklen2 = sizeof(source_addr2);    
                int recv_len = recvfrom(sock_info, rx_buffer, sizeof(rx_buffer) - 1, 0, (struct sockaddr *)&source_addr2, &socklen2);
                
		        if (len < 0) {
		            ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
		            break;
		        } else {
					vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS);          // 延时50ms

		            while(1)
					{
						if (ack_flag == 1) {
							serial_num++;
							if(serial_num == 32768)
							{
								serial_num = 0;
							}
						}
						ack_flag = 0;
                        // 阻塞直到发送完成
				        int err = sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
				        
				        if (err < 0) {
				            ESP_LOGE(TAG, "sock_csi:Error occurred during sending: errno %d", errno);
				            break;
				        } else {				        	
				        	//gettimeofday(&start, NULL ); 
				        	
				        }

				    	//时刻准备接收CSI数据
						 
                        uint8_t databuff[132*2] = {0}; //1024-132*2

						int len = recvfrom(sock_info, databuff, sizeof(databuff), 0, (struct sockaddr *)&source_addr2, &socklen2);
						
						if (len > 0)//接收到数据
						{
							memcpy(buffer_csi, databuff, sizeof(buffer_csi));
							
							for(int i = 0; i < sizeof(buffer_csi)/sizeof(buffer_csi[0]); i++)
							{
								STA_csi[i] = buffer_csi[i];
								// printf("%d	",STA_csi[i]);
							}

							{						
								cJSON* root   =  cJSON_CreateObject();
								cJSON* STA_csiArray = cJSON_CreateIntArray(STA_csi,sizeof(STA_csi)/sizeof(STA_csi[0]));  
								cJSON* AP_csiArray = cJSON_CreateIntArray(AP_csi,sizeof(AP_csi)/sizeof(AP_csi[0])); 
																
								cJSON_AddItemToObject(root, "AP_csiArray", AP_csiArray);
								cJSON_AddItemToObject(root, "STA_csiArray", STA_csiArray);
						
								char* json_ptr = cJSON_PrintUnformatted(root);
								printf("%s\n",json_ptr);

								cJSON_Delete(root);  
								free(json_ptr);

							}
							memset(databuff,0,sizeof(databuff));

							
						
						
						} 
						else 
						{
							ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
						}
						vTaskDelay(1);
				    	

						
					}
		        }
			}

		   
    
			
}

/*
 * Setting up a UDP server
 */
static void udp_server_task_csi(void *pvParameters)
{
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    char rx_buffer[BUF_SIZE];                         // 接收数据的缓冲区
	int16_t buffer_csi[BUF_SIZE];  

	int32_t temp = -1;                       

    static const char *payload = "Message from AP";

	// dest_addr：AP地址（IP+端口号）
	// source_addr：STA地址（IP+端口号）
	


    while (1)
	{
			struct sockaddr_in dest_addr;
			dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
			dest_addr.sin_family = AF_INET;
			dest_addr.sin_port = htons(PORT);                  // UDP端口号3333
			addr_family = AF_INET;
			ip_protocol = IPPROTO_IP;
			inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);  // 将主机的IP地址转换为字符串形式，并存储在 addr_str 中

  			struct sockaddr_in dest_addr2;
			dest_addr2.sin_addr.s_addr = htonl(INADDR_ANY);
			dest_addr2.sin_family = AF_INET;
			dest_addr2.sin_port = htons(PORT2);                // UDP端口号4444
			addr_family = AF_INET;
			ip_protocol = IPPROTO_IP;
			inet_ntoa_r(dest_addr2.sin_addr, addr_str, sizeof(addr_str) - 1);           
           

		    int sock_csi = socket(addr_family, SOCK_DGRAM, ip_protocol);
		    if (sock_csi < 0)
			{
		        ESP_LOGE(TAG, "Unable to create sock_csi: errno %d", errno);
		        break;
		    }
		    ESP_LOGI(TAG, "sock_csi created");

            int sock_info = socket(addr_family, SOCK_DGRAM, ip_protocol);
		    if (sock_info < 0)
			{
		        ESP_LOGE(TAG2, "Unable to create sock_info: errno %d", errno);
		        break;
		    }
		    ESP_LOGI(TAG2, "sock_info created");

		    int err = bind(sock_csi, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
		    if (err < 0) {
		        ESP_LOGE(TAG, "sock_csi unable to bind: errno %d", errno);
		    }
		    ESP_LOGI(TAG, "sock_csi bound, port %d", PORT);

            int err2 = bind(sock_info, (struct sockaddr *)&dest_addr2, sizeof(dest_addr2));
		    if (err2 < 0) {
		        ESP_LOGE(TAG2, "sock_info unable to bind: errno %d", errno);
		    }
		    ESP_LOGI(TAG2, "sock_info bound, port %d", PORT2);

		    // ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(&receive_csi_cb, NULL));  //回调函数只要遇到数据包就会产生csi

			
			while(1)
			{
                //ESP_LOGI(TAG, "Waiting for data");
		        struct sockaddr_in6 source_addr;
		        socklen_t socklen = sizeof(source_addr);
				// 这里的两个receive是为了确定发送方（STA）的具体地址
		        int len = recvfrom(sock_csi, &rx_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, &socklen);
		        struct sockaddr_in6 source_addr2;
		        socklen_t socklen2 = sizeof(source_addr2);    
                int recv_len = recvfrom(sock_info, rx_buffer, sizeof(rx_buffer) - 1, 0, (struct sockaddr *)&source_addr2, &socklen2);
                
		        if (len < 0) {
		            ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
		            break;
		        } else {
					vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS);          // 延时50ms

		            while(1)
					{
						if (ack_flag == 1) {
							serial_num++;
							if(serial_num == 32768)
							{
								serial_num = 0;
							}
						}
						ack_flag = 0;
                        // 阻塞直到发送完成
				        int err = sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
				        
				        if (err < 0) {
				            ESP_LOGE(TAG, "sock_csi:Error occurred during sending: errno %d", errno);
				            break;
				        } else {				        	
				        	//gettimeofday(&start, NULL ); 
				        	
				        }

				    	//时刻准备接收CSI数据
						 
						// char* jsonstr = "{\"username\":\"admin\",\"pwd\":123456}";
						// uint8_t databuff[1024+132*2] = {0}; //1024-132*2
                        uint8_t databuff[132*2] = {0}; //1024-132*2

						// uint8_t* databuff = malloc(1024+512); 
						int len = recvfrom(sock_info, databuff, sizeof(databuff), 0, (struct sockaddr *)&source_addr2, &socklen2);
						
						if (len > 0)//接收到数据
						{
							// printf("%d	:ssss\n",i++);
							memcpy(buffer_csi, databuff, sizeof(buffer_csi));
							// char* picture = (char *)(databuff+sizeof(buffer_csi));
						
							// printf(picture);
							// cJSON* picture_json = cJSON_Parse(picture);
							
							// char* p = cJSON_PrintUnformatted(picture_json);
							// printf(p);
							// printf("\n");
							// free(p);
							for(int i = 0; i < sizeof(buffer_csi)/sizeof(buffer_csi[0]); i++)
							{
								STA_csi[i] = buffer_csi[i];
								// printf("%d	",STA_csi[i]);
							}

							{						
								cJSON* root   =  cJSON_CreateObject();
								cJSON* STA_csiArray = cJSON_CreateIntArray(STA_csi,sizeof(STA_csi)/sizeof(STA_csi[0]));  
								cJSON* AP_csiArray = cJSON_CreateIntArray(AP_csi,sizeof(AP_csi)/sizeof(AP_csi[0])); 
																
								cJSON_AddItemToObject(root, "AP_csiArray", AP_csiArray);
								cJSON_AddItemToObject(root, "STA_csiArray", STA_csiArray);
								// cJSON_AddItemToObject(root, "picture", picture_json);
						
								char* json_ptr = cJSON_PrintUnformatted(root);
								printf("%s\n",json_ptr);

								cJSON_Delete(root);  
								free(json_ptr);

							}
							memset(databuff,0,sizeof(databuff));

							
							// vTaskDelay(20*INTERVAL_TIME / portTICK_PERIOD_MS); 
						
						
						} 
						else 
						{
							ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
						}
						// free(databuff);
						vTaskDelay(1);
				    	// vTaskDelay(INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds

						// int err2 = recvfrom(sock_info, buffer_csi, sizeof(buffer_csi), 0, (struct sockaddr *)&source_addr2, &socklen2);
						// // 检查接收是否成功
						// if (err2 >= 0) {
						// 	if( temp == buffer_csi[0]){
						// 		// 重传帧不打印
						// 	}
						// 	else{
						// 		printf("Receive CSI from STA!!!\n");
						// 		printf("serial_num_STA:,%d,%d,%d,%d,",buffer_csi[0], buffer_csi[1], buffer_csi[2], buffer_csi[3]);

	 	                // 		for(int i = 4; i < 132; i +=2)
		                // 		{
                        //     		int16_t imag = buffer_csi[i];
			            //     		int16_t real = buffer_csi[i+1];
			            //     		printf("%d,%d,", real, imag);
		                // 		}
		                // 		printf("\n\n");
						// 		temp = buffer_csi[0];
				
						// 		vTaskDelay(100*INTERVAL_TIME / portTICK_PERIOD_MS); // time between packets in milliseconds

						// 	}
						
						// } else {
						// 	ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
						// }

						
					}
		        }
			}

		    if (sock_csi != -1)	{
		        ESP_LOGE(TAG, "Shutting down sock_csi and restarting...");
		        shutdown(sock_csi, 0);
		        close(sock_csi);
		    }

		    if (sock_info != -1) {
		        ESP_LOGE(TAG, "Shutting down sock_info and restarting...");
		        shutdown(sock_info, 0);
		        close(sock_info);
		    }
    }
}

/*
 * Setting up a WiFi AP
 */
void wifi_init_softap(void)
{
	ESP_LOGI(TAG, "Entering wifi_init_softap");
    tcpip_adapter_init();
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
	cfg.csi_enable = 1;
	ESP_LOGI(TAG, "Starting esp_wifi_init");
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));

    wifi_config_t wifi_config =
	{
        .ap =
		{
            .ssid = EXAMPLE_ESP_WIFI_SSID,
            .ssid_len = strlen(EXAMPLE_ESP_WIFI_SSID),
            .password = EXAMPLE_ESP_WIFI_PASS,
            .max_connection = EXAMPLE_MAX_STA_CONN,
            .authmode = WIFI_AUTH_OPEN
        },
    };
    if (strlen(EXAMPLE_ESP_WIFI_PASS) == 0)
	{
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

	ESP_LOGI(TAG, "Starting esp_wifi_set_mode");
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(ESP_IF_WIFI_AP, &wifi_config));

    // Set a fixed MAC, Tx AMPDU has to be disabled
    uint8_t mac[6] = MAC_ADDR_AP1;
    ESP_ERROR_CHECK(esp_wifi_set_mac(ESP_IF_WIFI_AP, mac));
    
    //choose rate
    //esp_wifi_config_espnow_rate(WIFI_IF_AP, WIFI_PHY_RATE_MCS0_LGI);
    
 	ESP_LOGI(TAG, "Starting esp_wifi_start");
    ESP_ERROR_CHECK(esp_wifi_start());
    
    //set wifi channel
    uint8_t primary = PRIMARY_CHANNEL;
    ESP_ERROR_CHECK(esp_wifi_set_channel(primary, WIFI_SECOND_CHAN_NONE));
	/*
    uint8_t primary_test;
    wifi_second_chan_t second_test;
    esp_wifi_get_channel(&primary_test, &second_test);
    printf("serial_num primary_test:%d \n", primary_test);
	*/
    //Close wifi power saving mode
    esp_wifi_set_ps(WIFI_PS_NONE);
    
    // Choose rate
    /*esp_err_t esp_wifi_internal_set_fix_rate(wifi_interface_t ifx, bool en, wifi_phy_rate_t rate);
    ESP_ERROR_CHECK(esp_wifi_internal_set_fix_rate(ESP_IF_WIFI_AP, 1, WIFI_PHY_RATE_11M_S));*/
   
    wifi_promiscuous_filter_t filer_promi;
	wifi_promiscuous_filter_t filer_promi_ctrl;

	//uint32_t filter_promi_field = (0xFFFFFFFF);
	//uint32_t filter_promi_ctrl_field = (0xFF800000);
	uint32_t filter_promi_field = (0xFFFFFF82);
	uint32_t filter_promi_ctrl_field = (0x22000000);
	uint32_t filter_event=WIFI_EVENT_MASK_ALL;

	filer_promi.filter_mask = filter_promi_field;
	filer_promi_ctrl.filter_mask = filter_promi_ctrl_field;

	esp_wifi_set_promiscuous_filter(&filer_promi);
	esp_wifi_set_event_mask(filter_event);
	esp_wifi_set_promiscuous_ctrl_filter(&filer_promi_ctrl);

	ESP_ERROR_CHECK(esp_wifi_set_promiscuous(true));
	//esp_wifi_set_promiscuous_rx_cb(promi_cb);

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

    ESP_LOGI(TAG, "wifi_init_softap finished. SSID:%s, password:%s", EXAMPLE_ESP_WIFI_SSID, EXAMPLE_ESP_WIFI_PASS);
       
    // udp_server_task1();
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
	// 使用 strtok 函数将 src 字符串按照 separator 分隔符进行拆分。
	// strtok 函数会返回拆分后的第一个子字符串的指针，并将原字符串中的分隔符位置替换为 \0，以便后续使用。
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

static int do_TCP_retransmit(const int sock)
{
    int len;
    char rx_buffer[UART_BUF_SIZE];
    char tx_buffer[UART_BUF_SIZE];   
    while(1)     
    {
        len = recv(sock, rx_buffer, sizeof(rx_buffer) - 1, 0);
        if(len > 0)
        {
            rx_buffer[len] = '\0';
            printf("%s\n",rx_buffer);

        }
        else
        {
            return len;
        }
            
        vTaskDelay(1);

    }
    // do {
    //     len = recv(sock, rx_buffer, sizeof(rx_buffer) - 1, 0);

        // if (len < 0) {
        //     ESP_LOGE(TAG, "Error occurred during receiving: errno %d", errno);
        // } else if (len == 0) {
        //     ESP_LOGW(TAG, "Connection closed");
        // } else {
        //     rx_buffer[len] = 0; // Null-terminate whatever is received and treat it like a string
        //     ESP_LOGI(TAG, "uart Received %d bytes: %s", len, rx_buffer);

        //     // send() can return less bytes than supplied length.
        //     // Walk-around for robust implementation.
        //     int to_write = len;
        //     memcpy(tx_buffer,rx_buffer,len);
        //     while (to_write > 0) {
        //         int written = send(sock, tx_buffer + (len - to_write), to_write, 0);
        //         if (written < 0) {
        //             ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
        //         }
        //         to_write -= written;
        //     }
        // }
    // } while (len > 0);
}

static void udp_server_task_INFO(void *pvParameters)
{
    // uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    // char rx_buffer[BUF_SIZE];                         // 接收数据的缓冲区
	int16_t buffer_csi[BUF_SIZE];  
	// int32_t temp = -1;                       

    // static const char *payload = "Message from AP";
    
  	struct sockaddr_in dest_addr;
	dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	dest_addr.sin_family = AF_INET;
	dest_addr.sin_port = htons(PORT2);                // UDP端口号4444
	addr_family = AF_INET;
	ip_protocol = IPPROTO_IP;
	inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);           
           
    int err = -1;
    int sock_info = -1;

    sock_info = socket(addr_family, SOCK_DGRAM, ip_protocol);
	if (sock_info < 0)
	{
	    ESP_LOGE(TAG2, "Unable to create sock_info: errno %d", errno);	        
	}
	ESP_LOGI(TAG2, "sock_info created");

    while((err = bind(sock_info, (struct sockaddr *)&dest_addr, sizeof(dest_addr)))<0)
	{
		ESP_LOGE(TAG2, "sock_info unable to bind: errno %d", errno);
	}
	ESP_LOGI(TAG2, "sock_info bound, port %d", PORT2);    


    while (1)
	{
        fd_set set_info;
		FD_ZERO(&set_info);//清空
		FD_SET(sock_info,&set_info);//添加服务器句柄
			
		
        //ESP_LOGI(TAG, "Waiting for data");
		struct sockaddr_in6 source_addr;
		socklen_t socklen = sizeof(source_addr);
		
        // struct timeval ta = {5, 0};
		// int nRet = select(0,&sock_info,NULL,NULL,&ta);
		// if(nRet <=0)
		// {
		// 	printf("select超时\n");
        //     vTaskDelay(1);
		// 	continue;
		// }
        // else
        {
            //收
		    uint8_t databuff[132*2] = {0};
			if(recvfrom(sock_info,databuff,sizeof(databuff),0,(struct sockaddr *)&source_addr, &socklen)<0)
			{
				ESP_LOGE(TAG, "sock_info recv csi failed: errno %d", errno);
                vTaskDelay(1);
				continue;
			}
			memcpy(buffer_csi, databuff, sizeof(buffer_csi));
			if(buffer_csi[0] != AP_csi[0])	
            {
                // printf("AP和STA序列号不一致, 继续读取数据\n");
                continue;	

            }
			for(int i = 0; i < sizeof(buffer_csi)/sizeof(buffer_csi[0]); i++)
			{
				STA_csi[i] = buffer_csi[i];
			}
            if(buffer_csi[0] == AP_csi[0])
			{						
                cJSON* root   =  cJSON_CreateObject();
                cJSON* STA_csiArray = cJSON_CreateIntArray(STA_csi,sizeof(STA_csi)/sizeof(STA_csi[0]));  
                //cJSON* AP_csiArray = cJSON_CreateIntArray(AP_csi,sizeof(AP_csi)/sizeof(AP_csi[0])); 
                                                                    
                //cJSON_AddItemToObject(root, "AP_csiArray", AP_csiArray);
                cJSON_AddItemToObject(root, "STA_csiArray", STA_csiArray);
                            
                char* json_ptr = cJSON_PrintUnformatted(root);
                printf("%s\n",json_ptr);

                cJSON_Delete(root);  
                free(json_ptr);

			}
			memset(databuff,0,sizeof(databuff));

        }
	
		vTaskDelay(1);
				    				
		
	}
    
    vTaskDelete(NULL);
}

static void udp_server_task_CSI(void *pvParameters)
{
    uint32_t rx_num;
    char addr_str[128];
    int addr_family;
    int ip_protocol;

    // char rx_buffer[BUF_SIZE];                         // 接收数据的缓冲区
	// int16_t buffer_csi[BUF_SIZE];  
	// int32_t temp = -1;                       

    // static const char *payload = "Message from AP";
    struct sockaddr_in dest_addr;
	dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	dest_addr.sin_family = AF_INET;
	dest_addr.sin_port = htons(PORT);                  // UDP端口号3333
	addr_family = AF_INET;
	ip_protocol = IPPROTO_IP;
	inet_ntoa_r(dest_addr.sin_addr, addr_str, sizeof(addr_str) - 1);  // 将主机的IP地址转换为字符串形式，并存储在 addr_str 中
         
           
    int err = -1;
    int sock_csi = -1;
   
	sock_csi = socket(addr_family, SOCK_DGRAM, ip_protocol);
	if (sock_csi < 0)
	{
		ESP_LOGE(TAG, "Unable to create sock_csi: errno %d", errno);
	}
	ESP_LOGI(TAG, "sock_csi created");

  
    while((err = bind(sock_csi, (struct sockaddr *)&dest_addr, sizeof(dest_addr)))<0)
	{
		ESP_LOGE(TAG, "sock_csi unable to bind: errno %d", errno);
	}
	ESP_LOGI(TAG, "sock_csi bound, port %d", PORT); 

    while (1)
	{

        fd_set set_csi;
		FD_ZERO(&set_csi);//清空
		FD_SET(sock_csi,&set_csi);//添加服务器句柄
		
        // //6.2、SELECT查询，看哪个句柄有信号
		// struct timeval ta = {10, 0};
		// int nRet = select(0, &sock_csi,NULL,NULL,&ta);
		// if(nRet <=0)
		// {
		// 	printf("select超时\n");
		// 	continue;
		// }
		// // 6.3、根据查询结果进行处理
		// // 没有什么问题就是可以收信息
		// if(nRet > 0)
		{
			//收
			struct sockaddr_in6 source_addr;
		    socklen_t socklen = sizeof(source_addr);
			
			if(recvfrom(sock_csi,&rx_num,sizeof(rx_num),0, (struct sockaddr *)&source_addr, &socklen)<0)
			{
				// printf("服务器recvfrom失败错误码为：%d\n",err);
                vTaskDelay(1);
				continue;
                
			}
			// printf("服务器recvfrom消息是:%d\n",rx_num);
			
			if (ack_flag == 1) 
            {
				serial_num++;
				if(serial_num == 32768)
				{
					serial_num = 0;
				}
			}
			ack_flag = 0;
            // 阻塞直到发送完成
			while(sendto(sock_csi, &serial_num, sizeof(uint32_t), 0, (struct sockaddr *)&source_addr, sizeof(source_addr))<0)
			{
				// printf("服务器sendto失败错误码为: %d\n",err);
                vTaskDelay(1);
			}
            // printf("服务器recvfrom消息是:%d\n",serial_num);
		}
        // close(sock_csi);
        vTaskDelay(1);
    }
		
    vTaskDelete(NULL);
}

static void tcp_server_task_pic(void *pvParameters)
{
    
    int addr_family = (int)pvParameters;
    int ip_protocol = 0;
    struct sockaddr_in local;
    struct sockaddr_in peer;
    int new_fd = 0;
    int ret = 0;
    socklen_t addrlen = 0;
  

    struct sockaddr_storage dest_addr;

    if (addr_family == AF_INET) {
        struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
        dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
        dest_addr_ip4->sin_family = AF_INET;
        dest_addr_ip4->sin_port = htons(TCP_PORT);
        ip_protocol = IPPROTO_IP;
    }
#ifdef CONFIG_EXAMPLE_IPV6
    else if (addr_family == AF_INET6) {
        struct sockaddr_in6 *dest_addr_ip6 = (struct sockaddr_in6 *)&dest_addr;
        bzero(&dest_addr_ip6->sin6_addr.un, sizeof(dest_addr_ip6->sin6_addr.un));
        dest_addr_ip6->sin6_family = AF_INET6;
        dest_addr_ip6->sin6_port = htons(PORT);
        ip_protocol = IPPROTO_IPV6;
    }
#endif

    int listen_sock = socket(addr_family, SOCK_STREAM, ip_protocol);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        // vTaskDelete(NULL);
        // return;
    }
    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#if defined(CONFIG_EXAMPLE_IPV4) && defined(CONFIG_EXAMPLE_IPV6)
    // Note that by default IPV6 binds to both protocols, it is must be disabled
    // if both protocols used at the same time (used in CI)
    setsockopt(listen_sock, IPPROTO_IPV6, IPV6_V6ONLY, &opt, sizeof(opt));
#endif

    ESP_LOGI(TAG, "Socket created");
    
    int err = bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err != 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        ESP_LOGE(TAG, "IPPROTO: %d", addr_family);
        // goto CLEAN_UP;
    }
    ESP_LOGI(TAG, "Socket bound, port %d", TCP_PORT);

    err = listen(listen_sock, 10);
    if (err != 0) {
        ESP_LOGE(TAG, "Error occurred during listen: errno %d", errno);
        // goto CLEAN_UP;;
    }

    int flags = fcntl(listen_sock, F_GETFL, 0);        //获取文件的flags值。
    fcntl(listen_sock, F_SETFL, flags | O_NONBLOCK);   //设置成非阻塞模式；

    fd_set rfds;
    fd_set rfds_storage;
    FD_ZERO(&rfds_storage);
    FD_SET(listen_sock, &rfds_storage);
    
    int max_fd = listen_sock;
    while (1) {
        rfds = rfds_storage;
        struct  timeval tv = {.tv_sec = 5, .tv_usec = 0};
        ret = select(max_fd + 1, &rfds, NULL, NULL, &tv);
        if (ret == -1) {
            // perror("select error");
            continue;
        } else if (ret == 0) {
            // printf("select timeout\n");
            continue;
        } else {
            // printf("select ok\n");
        }
        
        for (int fd = 0; fd < max_fd + 1; fd++) {
            if (FD_ISSET(fd, &rfds)) {
                if (fd == listen_sock) {
                    addrlen = sizeof(peer);
                    new_fd = accept(listen_sock, (struct sockaddr *)&peer, &addrlen);
                    if (new_fd == -1) {
                        // perror("accept error");
                        continue;
                    }
                    FD_SET(new_fd, &rfds_storage);
                    max_fd = (new_fd <= max_fd) ? max_fd : new_fd;
                    // printf("accept success new fd:%d\n", new_fd);
                } else {
                    // memset(recv_buf, 0, BUF_SIZE);
                    char recv_buf[UART_BUF_SIZE];
                    ret = recv(fd, recv_buf, UART_BUF_SIZE, 0);
                    // ret = do_TCP_retransmit(fd);    
                    // printf("new data %d\n", ret);
                    if (ret <= 0) {
                        // printf("fs :%d closed\n", fd);
                        close(fd);
                        FD_CLR(fd, &rfds_storage);
                    } else {
                        // printf("recv len:%d, %s\n", ret, recv_buf);
                        recv_buf[ret] = '\0';
                        printf("%s\n",recv_buf);
                    }
                }
            }
        }
    }
 

    vTaskDelete(NULL);
}
static void tcp_server_task(void *pvParameters)
{
    char addr_str[128];
    int addr_family = (int)pvParameters;
    int ip_protocol = 0;
    int keepAlive = 1;
    int keepIdle = 1;
    int keepInterval = 1;
    int keepCount = 1;
    struct sockaddr_storage dest_addr;

    if (addr_family == AF_INET) {
        struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
        dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
        dest_addr_ip4->sin_family = AF_INET;
        dest_addr_ip4->sin_port = htons(TCP_PORT);
        ip_protocol = IPPROTO_IP;
    }
#ifdef CONFIG_EXAMPLE_IPV6
    else if (addr_family == AF_INET6) {
        struct sockaddr_in6 *dest_addr_ip6 = (struct sockaddr_in6 *)&dest_addr;
        bzero(&dest_addr_ip6->sin6_addr.un, sizeof(dest_addr_ip6->sin6_addr.un));
        dest_addr_ip6->sin6_family = AF_INET6;
        dest_addr_ip6->sin6_port = htons(PORT);
        ip_protocol = IPPROTO_IPV6;
    }
#endif

    int listen_sock = socket(addr_family, SOCK_STREAM, ip_protocol);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }
    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#if defined(CONFIG_EXAMPLE_IPV4) && defined(CONFIG_EXAMPLE_IPV6)
    // Note that by default IPV6 binds to both protocols, it is must be disabled
    // if both protocols used at the same time (used in CI)
    setsockopt(listen_sock, IPPROTO_IPV6, IPV6_V6ONLY, &opt, sizeof(opt));
#endif

    ESP_LOGI(TAG, "Socket created");

    int err = bind(listen_sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
    if (err != 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        ESP_LOGE(TAG, "IPPROTO: %d", addr_family);
        goto CLEAN_UP;
    }
    ESP_LOGI(TAG, "Socket bound, port %d", TCP_PORT);

    err = listen(listen_sock, 1);
    if (err != 0) {
        ESP_LOGE(TAG, "Error occurred during listen: errno %d", errno);
        goto CLEAN_UP;
    }

    while (1) {

        ESP_LOGI(TAG, "Socket listening");

        struct sockaddr_storage source_addr; // Large enough for both IPv4 or IPv6
        socklen_t addr_len = sizeof(source_addr);
        int sock = accept(listen_sock, (struct sockaddr *)&source_addr, &addr_len);
        if (sock < 0) {
            ESP_LOGE(TAG, "Unable to accept connection: errno %d", errno);
            break;
        }

        // Set tcp keepalive option
        setsockopt(sock, SOL_SOCKET, SO_KEEPALIVE, &keepAlive, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPIDLE, &keepIdle, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPINTVL, &keepInterval, sizeof(int));
        setsockopt(sock, IPPROTO_TCP, TCP_KEEPCNT, &keepCount, sizeof(int));
        // Convert ip address to string
        if (source_addr.ss_family == PF_INET) {
            inet_ntoa_r(((struct sockaddr_in *)&source_addr)->sin_addr, addr_str, sizeof(addr_str) - 1);
        }
#ifdef CONFIG_EXAMPLE_IPV6
        else if (source_addr.ss_family == PF_INET6) {
            inet6_ntoa_r(((struct sockaddr_in6 *)&source_addr)->sin6_addr, addr_str, sizeof(addr_str) - 1);
        }
#endif
        ESP_LOGI(TAG, "Socket accepted ip address: %s", addr_str);

        do_TCP_retransmit(sock);

        shutdown(sock, 0);
        close(sock);
    }

CLEAN_UP:
    close(listen_sock);
    vTaskDelete(NULL);
}

static void do_UDP_retransmit(const int sock)
{
    char rx_buffer[128];
    char tx_buffer[128];

    char addr_str[128];
    struct sockaddr_storage source_addr; // Large enough for both IPv4 or IPv6
    socklen_t socklen = sizeof(source_addr);

    #if defined(CONFIG_LWIP_NETBUF_RECVINFO) && !defined(CONFIG_EXAMPLE_IPV6)
        struct iovec iov;
        struct msghdr msg;
        struct cmsghdr *cmsgtmp;
        u8_t cmsg_buf[CMSG_SPACE(sizeof(struct in_pktinfo))];

        iov.iov_base = rx_buffer;
        iov.iov_len = sizeof(rx_buffer);
        msg.msg_control = cmsg_buf;
        msg.msg_controllen = sizeof(cmsg_buf);
        msg.msg_flags = 0;
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_name = (struct sockaddr *)&source_addr;
        msg.msg_namelen = socklen;
    #endif
    while (1) {
        ESP_LOGI(TAG, "Waiting for data");
        #if defined(CONFIG_LWIP_NETBUF_RECVINFO) && !defined(CONFIG_EXAMPLE_IPV6)
            int len = recvmsg(sock, &msg, 0);
        #else
            int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer) - 1, 0, (struct sockaddr *)&source_addr, &socklen);
        #endif
            // Error occurred during receiving
            if (len < 0) {
                ESP_LOGE(TAG, "recvfrom failed: errno %d", errno);
                break;
                }
                // Data received
                else {
                    // Get the sender's ip address as string
                    if (source_addr.ss_family == PF_INET) {
                        inet_ntoa_r(((struct sockaddr_in *)&source_addr)->sin_addr, addr_str, sizeof(addr_str) - 1);
        #if defined(CONFIG_LWIP_NETBUF_RECVINFO) && !defined(CONFIG_EXAMPLE_IPV6)
                    for ( cmsgtmp = CMSG_FIRSTHDR(&msg); cmsgtmp != NULL; cmsgtmp = CMSG_NXTHDR(&msg, cmsgtmp) ) {
                        if ( cmsgtmp->cmsg_level == IPPROTO_IP && cmsgtmp->cmsg_type == IP_PKTINFO ) {
                            struct in_pktinfo *pktinfo;
                            pktinfo = (struct in_pktinfo*)CMSG_DATA(cmsgtmp);
                            ESP_LOGI(TAG, "dest ip: %s\n", inet_ntoa(pktinfo->ipi_addr));
                            }
                        }
        #endif
            } else if (source_addr.ss_family == PF_INET6) {
                    inet6_ntoa_r(((struct sockaddr_in6 *)&source_addr)->sin6_addr, addr_str, sizeof(addr_str) - 1);
            }

            rx_buffer[len] = 0; // Null-terminate whatever we received and treat like a string...
            ESP_LOGI(TAG, "Received %d bytes from %s:", len, addr_str);
            ESP_LOGI(TAG, "%s", rx_buffer);
            memcpy(tx_buffer,rx_buffer,len);
            int err = sendto(sock, tx_buffer, len, 0, (struct sockaddr *)&source_addr, sizeof(source_addr));
            if (err < 0) {
                ESP_LOGE(TAG, "Error occurred during sending: errno %d", errno);
                break;
            }
        }
    }
}
static void udp_server_task(void *pvParameters)
{
    int addr_family = (int)pvParameters;
    int ip_protocol = 0;
    struct sockaddr_in6 dest_addr;

    while (1) {

        if (addr_family == AF_INET) {
            struct sockaddr_in *dest_addr_ip4 = (struct sockaddr_in *)&dest_addr;
            dest_addr_ip4->sin_addr.s_addr = htonl(INADDR_ANY);
            dest_addr_ip4->sin_family = AF_INET;
            dest_addr_ip4->sin_port = htons(UDP_PORT);
            ip_protocol = IPPROTO_IP;
        } else if (addr_family == AF_INET6) {
            bzero(&dest_addr.sin6_addr.un, sizeof(dest_addr.sin6_addr.un));
            dest_addr.sin6_family = AF_INET6;
            dest_addr.sin6_port = htons(UDP_PORT);
            ip_protocol = IPPROTO_IPV6;
        }

        int sock = socket(addr_family, SOCK_DGRAM, ip_protocol);
        if (sock < 0) {
            ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
            break;
        }
        ESP_LOGI(TAG, "Socket created");

#if defined(CONFIG_LWIP_NETBUF_RECVINFO) && !defined(CONFIG_EXAMPLE_IPV6)
        int enable = 1;
        lwip_setsockopt(sock, IPPROTO_IP, IP_PKTINFO, &enable, sizeof(enable));
#endif

#if defined(CONFIG_EXAMPLE_IPV4) && defined(CONFIG_EXAMPLE_IPV6)
        if (addr_family == AF_INET6) {
            // Note that by default IPV6 binds to both protocols, it is must be disabled
            // if both protocols used at the same time (used in CI)
            int opt = 1;
            setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
            setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, &opt, sizeof(opt));
        }
#endif

        int err = bind(sock, (struct sockaddr *)&dest_addr, sizeof(dest_addr));
        if (err < 0) {
            ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        }
        ESP_LOGI(TAG, "Socket bound, port %d", UDP_PORT);

        do_UDP_retransmit(sock);

        if (sock != -1) {
            ESP_LOGE(TAG, "Shutting down socket and restarting...");
            shutdown(sock, 0);
            close(sock);
        }
    }
    vTaskDelete(NULL);
}

void start_task()
{
    #ifdef CONFIG_EXAMPLE_IPV4
        // xTaskCreate(tcp_server_task, "tcp_server_task", 4096, (void*)AF_INET, 5, NULL);
        // xTaskCreate(udp_server_task_csi, "udp_server_task_csi", 4096, (void*)AF_INET, 5, NULL);
        xTaskCreate(udp_server_task_CSI, "udp_server_task_csi", 4096, NULL, 6, NULL);
        xTaskCreate(udp_server_task_INFO, "udp_server_task_info", 4096, NULL, 5, NULL);
        xTaskCreate(tcp_server_task_pic, "tcp_server_task_pic", 4096, (void*)AF_INET, 5, NULL);
        
        // xTaskCreate(udp_server_task, "udp_server", 4096, (void*)AF_INET, 5, NULL);
        // tcp_server_task_pic((void*)AF_INET);
        // udp_server_task_csi_test((void*)AF_INET);
    #endif
    #ifdef CONFIG_EXAMPLE_IPV6
        xTaskCreate(tcp_server_task, "tcp_server_task", 4096, (void*)AF_INET6, 5, NULL);
        xTaskCreate(udp_server_task, "udp_server", 4096, (void*)AF_INET6, 5, NULL);
    #endif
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
    
	//uart_init_c();
  
    ESP_LOGI(TAG, "ESP_WIFI_MODE_AP");
    wifi_init_softap();
    
    start_task();
    
	
}
