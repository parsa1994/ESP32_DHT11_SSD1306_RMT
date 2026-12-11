#include<stdio.h>
#include<unistd.h>
#include<string.h>
#include"driver/gpio.h"
#include"driver/rmt_rx.h"
#include"freertos/FreeRTOS.h"
#include"freertos/task.h"
#include"ssd1306.h"

#define SCL 4
#define SDA 5
#define DHT11 10

void delay(int t){
    usleep(t);
}

TaskHandle_t task_handle;
rmt_symbol_word_t rmt_symbol[100];

bool rmtDone(rmt_channel_handle_t channel, const rmt_rx_done_event_data_t* edata, void* user_data){
    xTaskResumeFromISR(task_handle);
    return true;
}

void app_main(void){
    SSD1306_t oled;
    i2c_master_init(&oled, SDA, SCL, -1);
    ssd1306_init(&oled, 128, 64);
    ssd1306_clear_screen(&oled, false);

    char line1[20];
    char line2[20];

    rmt_channel_handle_t channel_handle;
    rmt_rx_channel_config_t channel_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .gpio_num = DHT11,
        .mem_block_symbols = 48,
        .resolution_hz = 1000000,
        .flags.invert_in = false,
        .flags.with_dma = false,
    };
    rmt_new_rx_channel(&channel_cfg, &channel_handle);

    rmt_rx_event_callbacks_t channel_callback = {
        .on_recv_done = rmtDone,
    };
    rmt_rx_register_event_callbacks(channel_handle, &channel_callback, &task_handle);

    rmt_receive_config_t channel_receive_cfg = {
        .signal_range_min_ns = 2000,
        .signal_range_max_ns = 900000,
    };

    task_handle = xTaskGetCurrentTaskHandle();

    rmt_enable(channel_handle);

    while (1)
    {
        gpio_reset_pin(DHT11);
        gpio_set_direction(DHT11, GPIO_MODE_OUTPUT);
        gpio_set_level(DHT11, 0);
        delay(20000);
        gpio_set_level(DHT11, 1);
        delay(30);
        gpio_set_direction(DHT11, GPIO_MODE_INPUT);

        while(gpio_get_level(DHT11) == 1){};
        while(gpio_get_level(DHT11) == 0){};
        while(gpio_get_level(DHT11) == 1){};

        rmt_receive(channel_handle, rmt_symbol, sizeof(rmt_symbol), &channel_receive_cfg);

        vTaskSuspend(task_handle);

        uint8_t byte1 = 0;
        uint8_t byte2 = 0;
        uint8_t byte3 = 0;
        uint8_t byte4 = 0;
        uint8_t checksum = 0;

        for (int i = 0; i < 40; ++i){
            switch (i/8)
            {
            case 0:
                byte1 = byte1 << 1;
                byte1 = byte1 | (rmt_symbol[i].duration0 > 50);
                break;
            case 1:
                byte2 = byte2 << 1;
                byte2 = byte2 | (rmt_symbol[i].duration0 > 50);
                break;
            case 2:
                byte3 = byte3 << 1;
                byte3 = byte3 | (rmt_symbol[i].duration0 > 50);
                break;
            case 3:
                byte4 = byte4 << 1;
                byte4 = byte4 | (rmt_symbol[i].duration0 > 50);
                break;
            case 4:
                checksum = checksum << 1;
                checksum = checksum | (rmt_symbol[i].duration0 > 50);
                break;
            }
        }

        printf("CHECKSUM -> %X    COMPARE -> %X\n", checksum, (byte1 + byte2 + byte3 + byte4) & 0xFF);

        float humidity = (float)byte1;
        printf("HUMIDITY -> %.2f %%\n", humidity);

        int neg = byte3 & 0x80;
        float temperature = (float)(byte3 & 0x7F);
        if(neg>0)
            temperature = -temperature;
        printf("TEMPERATURE -> %.2f C\n\n", temperature);
        printf("*********************************\n\n");

        snprintf(line1, sizeof(line1), "TEMP    %.2f C\n", temperature);
        snprintf(line2, sizeof(line2), "HUMI    %.2f %%\n", humidity);

        ssd1306_clear_screen(&oled, false);
        ssd1306_display_text(&oled, 0, line1, strlen(line1), false);
        ssd1306_display_text(&oled, 2, line2, strlen(line2), false);

        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }
}