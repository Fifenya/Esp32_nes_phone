#include "speaker.h"
#include <string.h>
#include "driver/dac_continuous.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#define CHUNK 256

static dac_continuous_handle_t dac;
static StreamBufferHandle_t stream;

static void speaker_task(void *arg)
{
    static uint8_t buf[CHUNK];
    int silent = 0;
    for (;;) {
        size_t n = xStreamBufferReceive(stream, buf, CHUNK, pdMS_TO_TICKS(40));
        if (n) silent = 0;
        else if (silent < 8) {   // данных нет: вытесняем из DMA остатки нулями,
            memset(buf, 0, CHUNK); // чтобы на пине не осталось постоянного напряжения
            n = CHUNK;
            silent++;
        } else continue;
        dac_continuous_write(dac, buf, n, NULL, 200);
    }
}

void speaker_init(void)
{
    dac_continuous_config_t cfg = {
        .chan_mask = DAC_CHANNEL_MASK_CH1,   // GPIO26
        .desc_num = 4,
        .buf_size = 1024,
        .freq_hz = 22050,
        .clk_src = DAC_DIGI_CLK_SRC_DEFAULT,
        .chan_mode = DAC_CHANNEL_MODE_SIMUL,
    };
    ESP_ERROR_CHECK(dac_continuous_new_channels(&cfg, &dac));
    ESP_ERROR_CHECK(dac_continuous_enable(dac));
    stream = xStreamBufferCreate(2048, CHUNK);
    xTaskCreatePinnedToCore(speaker_task, "speaker", 3072, NULL, 5, NULL, 0);
}

void speaker_write(const uint8_t *pcm, size_t len)
{
    uint8_t out[64];
    while (len) {
        size_t n = len < sizeof(out) ? len : sizeof(out);
        // тишина = 0 В: без сигнала ток через динамик не идёт
        for (size_t i = 0; i < n; i++) out[i] = pcm[i] > 128 ? pcm[i] - 128 : 0;
        xStreamBufferSend(stream, out, n, 0);
        pcm += n;
        len -= n;
    }
}
