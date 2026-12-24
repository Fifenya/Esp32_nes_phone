// Звук для ESP32-S3: I2S на усилитель MAX98357A
#include "speaker.h"
#include "board.h"
#include "driver/i2s_std.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#define CHUNK 256

static i2s_chan_handle_t tx;
static StreamBufferHandle_t stream;

static void speaker_task(void *arg)
{
    static uint8_t in[CHUNK];
    static int16_t out[CHUNK];
    for (;;) {
        size_t n = xStreamBufferReceive(stream, in, CHUNK, portMAX_DELAY);
        for (size_t i = 0; i < n; i++) out[i] = (int16_t)((in[i] - 128) * 180);
        size_t written;
        i2s_channel_write(tx, out, n * sizeof(out[0]), &written, 200);
    }
}

void speaker_init(void)
{
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.auto_clear = true;          // нет данных — в усилитель идёт тишина
    ESP_ERROR_CHECK(i2s_new_channel(&chan, &tx, NULL));
    i2s_std_config_t cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(22050),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = PIN_I2S_BCLK,
            .ws = PIN_I2S_LRC,
            .dout = PIN_I2S_DIN,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(tx, &cfg));
    ESP_ERROR_CHECK(i2s_channel_enable(tx));
    stream = xStreamBufferCreate(2048, 1);
    xTaskCreatePinnedToCore(speaker_task, "speaker", 3072, NULL, 5, NULL, 0);
}

void speaker_write(const uint8_t *pcm, size_t len)
{
    xStreamBufferSend(stream, pcm, len, 0);   // не блокируем эмулятор
}
