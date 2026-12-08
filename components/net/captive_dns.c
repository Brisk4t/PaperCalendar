#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "wifi.h"

static volatile bool running;

static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    struct timeval timeout = {.tv_usec = 500000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    bind(sock, (struct sockaddr *)&addr, sizeof addr);
    while (running) {
        uint8_t p[300];
        struct sockaddr_in from;
        socklen_t from_len = sizeof from;
        int n = recvfrom(sock, p, sizeof p - 16, 0, (struct sockaddr *)&from, &from_len);
        if (n < 17 || p[5] != 1) continue; // exactly one question
        // find the end of the question, dropping anything after it
        int q = 12;
        while (q < n && p[q]) q += p[q] + 1;
        q += 5;
        if (q > n) continue;
        bool is_a = p[q - 4] == 0 && p[q - 3] == 1;
        p[2] = 0x84;
        p[3] = 0;
        memset(p + 6, 0, 6);
        p[7] = is_a;
        if (is_a) {
            // name pointer, type A, class IN, 10 s TTL, 192.168.4.1
            static const uint8_t answer[] = {0xC0, 12, 0, 1, 0, 1, 0, 0, 0, 10, 0, 4, 192, 168, 4, 1};
            memcpy(p + q, answer, sizeof answer);
            q += sizeof answer;
        }
        sendto(sock, p, q, 0, (struct sockaddr *)&from, from_len);
    }
    close(sock);
    vTaskDelete(NULL);
}

void captive_dns_start(void)
{
    running = true;
    xTaskCreate(dns_task, "dns", 3072, NULL, 5, NULL);
}

void captive_dns_stop(void) { running = false; }
