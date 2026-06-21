#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/uart.h>
#include <stdio.h>

#define FILTER_WINDOW_SIZE 20

// ================= ESTADO =================
static volatile int g_filter_enabled = 1;
static volatile uint32_t g_sample_freq_hz = 1000; // Defina a frequência desejada aqui

// ================= PACKET =================
struct sensor_packet {
    uint32_t timestamp;
    double x_val;
};

K_MSGQ_DEFINE(tx_msgq, sizeof(struct sensor_packet), 32, 4);

// ================= FILTRO =================
static double x_history[FILTER_WINDOW_SIZE];
static int hist_idx = 0;

static double aplicar_filtro(double v)
{
    x_history[hist_idx] = v;
    hist_idx = (hist_idx + 1) % FILTER_WINDOW_SIZE;

    double soma = 0.0, pesos = 0.0;
    for (int i = 0; i < FILTER_WINDOW_SIZE; i++) {
        soma += x_history[i] * (i + 1);
        pesos += (i + 1);
    }
    return soma / pesos;
}

// ================= THREAD SENSOR =================
void sensor_thread_fn(void *p1, void *p2, void *p3)
{
    const struct device *dev = DEVICE_DT_GET_ONE(nxp_mma8451q);
    struct sensor_value accel[3];
    struct sensor_packet pkt;

    while (1) {
        if (!device_is_ready(dev)) {
            k_msleep(1000);
            continue;
        }

        if (sensor_sample_fetch(dev) == 0) {
            sensor_channel_get(dev, SENSOR_CHAN_ACCEL_XYZ, accel);
            double x = sensor_value_to_double(&accel[0]);
            
            // Registro do timestamp imediato após a leitura
            pkt.timestamp = k_uptime_get_32();
            pkt.x_val = g_filter_enabled ? aplicar_filtro(x) : x;

            if (k_msgq_put(&tx_msgq, &pkt, K_NO_WAIT) != 0) {
                // Fila cheia: descarta a mais antiga para garantir que o PC receba dados recentes
                struct sensor_packet dummy;
                k_msgq_get(&tx_msgq, &dummy, K_NO_WAIT);
                k_msgq_put(&tx_msgq, &pkt, K_NO_WAIT);
            }
        }

        uint32_t period_ms = 1000 / (g_sample_freq_hz > 0 ? g_sample_freq_hz : 1);
        k_msleep(period_ms);
    }
}

// ================= THREAD TX (UART) =================
void comm_tx_thread_fn(void *p1, void *p2, void *p3)
{
    const struct device *uart = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
    struct sensor_packet pkt;
    char buf[64];

    while (1) {
        if (k_msgq_get(&tx_msgq, &pkt, K_MSEC(100)) == 0) {
            int len = snprintf(buf, sizeof(buf), "D:%u,%.4f\n", pkt.timestamp, pkt.x_val);
            for (int i = 0; i < len; i++) {
                uart_poll_out(uart, buf[i]);
            }
        }
    }
}

// ================= DEFINIÇÃO DAS THREADS =================
K_THREAD_DEFINE(sensor_tid, 1024, sensor_thread_fn, NULL, NULL, NULL, 5, 0, 0);
K_THREAD_DEFINE(comm_tx_tid, 1024, comm_tx_thread_fn, NULL, NULL, NULL, 6, 0, 0);