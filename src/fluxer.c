#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/select.h>
#include <curl/curl.h>
#include <cjson/cJSON.h>
#include "fluxer.h"

// --- REST API: Send Message ---
int fluxer_send_message(FluxerClient *client, const char *channel_id, const char *content) {
    CURL *curl;
    CURLcode res;
    char url[256];

    snprintf(url, sizeof(url), "%s/channels/%s/messages", client->api_base_url, channel_id);

    curl = curl_easy_init();
    if(curl) {
        struct curl_slist *headers = NULL;
        char auth_header[256];

        snprintf(auth_header, sizeof(auth_header), "Authorization: Bot %s", client->token);
        headers = curl_slist_append(headers, auth_header);
        headers = curl_slist_append(headers, "Content-Type: application/json");

        cJSON *json = cJSON_CreateObject();
        cJSON_AddStringToObject(json, "content", content);
        char *payload = cJSON_PrintUnformatted(json);

        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload);

        // Timeout prevents this HTTP request from blocking the bot forever
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 3L);

        res = curl_easy_perform(curl);

        cJSON_free(payload);
        cJSON_Delete(json);
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);

        return (res == CURLE_OK) ? 0 : -1;
    }
    return -1;
}

// --- WebSocket Gateway: Connect & Listen ---
int fluxer_connect(FluxerClient *client) {
    CURL *ws_curl = curl_easy_init();
    if (!ws_curl) return -1;

    // 1. Configure for WebSockets
    // We must pass the wss:// URL and set CONNECT_ONLY to 2L for WebSockets
    char ws_url[256];
    snprintf(ws_url, sizeof(ws_url), "wss://%s/?v=1&encoding=json", client->gateway_url);

    curl_easy_setopt(ws_curl, CURLOPT_URL, ws_url);
    curl_easy_setopt(ws_curl, CURLOPT_CONNECT_ONLY, 2L);

    printf("[Gateway] Dialing %s...\n", ws_url);
    CURLcode res = curl_easy_perform(ws_curl);
    if (res != CURLE_OK) {
        printf("[Gateway] Failed to connect: %s\n", curl_easy_strerror(res));
        curl_easy_cleanup(ws_curl);
        return -1;
    }
    printf("[Gateway] Connected!\n");

    // 2. Extract the raw socket from curl so we can watch it with select()
    curl_socket_t sockfd;
    curl_easy_getinfo(ws_curl, CURLINFO_ACTIVESOCKET, &sockfd);

    time_t last_heartbeat = time(NULL);
    client->identify_sent = 0;

    // 3. The Event Loop
    while (1) {
        // --- A. Handle Authentication (IDENTIFY) ---
        if (!client->identify_sent) {
            cJSON *identify = cJSON_CreateObject();
            cJSON_AddNumberToObject(identify, "op", 2);

            cJSON *d = cJSON_CreateObject();
            cJSON_AddStringToObject(d, "token", client->token);

            // --- The Required Fields I Left Out ---
            cJSON_AddNumberToObject(d, "intents", 513);

            cJSON *properties = cJSON_CreateObject();
            cJSON_AddStringToObject(properties, "os", "linux");
            cJSON_AddStringToObject(properties, "browser", "fluxer-c-bot");
            cJSON_AddStringToObject(properties, "device", "fluxer-c-bot");

            cJSON_AddItemToObject(d, "properties", properties);
            // --------------------------------------

            cJSON_AddItemToObject(identify, "d", d);

            char *payload = cJSON_PrintUnformatted(identify);
            size_t sent;
            curl_ws_send(ws_curl, payload, strlen(payload), &sent, 0, CURLWS_TEXT);

            printf("[Gateway] IDENTIFY payload sent.\n");
            client->identify_sent = 1;

            cJSON_free(payload);
            cJSON_Delete(identify);
        }

        // --- B. Handle Heartbeat (Every 30 seconds) ---
        time_t now = time(NULL);
        if (difftime(now, last_heartbeat) >= 30) {
            cJSON *heartbeat = cJSON_CreateObject();
            cJSON_AddNumberToObject(heartbeat, "op", 1);
            cJSON_AddNullToObject(heartbeat, "d");

            char *payload = cJSON_PrintUnformatted(heartbeat);
            size_t sent;
            curl_ws_send(ws_curl, payload, strlen(payload), &sent, 0, CURLWS_TEXT);

            printf("[Gateway] Heartbeat sent.\n");
            last_heartbeat = now;

            cJSON_free(payload);
            cJSON_Delete(heartbeat);
        }

        // --- C. Poll the Network (Non-Blocking) ---
        fd_set read_fds;
        FD_ZERO(&read_fds);
        FD_SET(sockfd, &read_fds);

        // Wait up to 100ms for incoming data. This prevents 100% CPU usage.
        struct timeval tv = {0, 100000};
        int ready = select((int)sockfd + 1, &read_fds, NULL, NULL, &tv);

        // --- D. Read and Parse Incoming Data ---
        if (ready > 0) {
            size_t rlen;
            const struct curl_ws_frame *meta;
            char buffer[4096]; // Standard buffer size for basic messages

            res = curl_ws_recv(ws_curl, buffer, sizeof(buffer) - 1, &rlen, &meta);

            if (res == CURLE_OK && rlen > 0) {
                buffer[rlen] = '\0'; // Null-terminate the JSON string

                cJSON *payload = cJSON_Parse(buffer);
                if (payload) {
                    cJSON *event_type = cJSON_GetObjectItemCaseSensitive(payload, "t");

		    // The library currently only responds to MESSAGE_CREATE events, which are then forwarded to client->on_message_create
                    if (cJSON_IsString(event_type) && strcmp(event_type->valuestring, "MESSAGE_CREATE") == 0) {
                        cJSON *data = cJSON_GetObjectItemCaseSensitive(payload, "d");
                        cJSON *ch_id = cJSON_GetObjectItemCaseSensitive(data, "channel_id");
                        cJSON *content = cJSON_GetObjectItemCaseSensitive(data, "content");

                        if (cJSON_IsString(ch_id) && cJSON_IsString(content) && client->on_message_create) {
                            client->on_message_create(client, ch_id->valuestring, content->valuestring);
                        }
                    }
                    cJSON_Delete(payload);
                }
            } else if (res != CURLE_AGAIN) {
                printf("[Gateway] Connection lost or closed by server.\n");
                break; // Exit the loop so we can reconnect or shutdown
            }
        }
    }

    curl_easy_cleanup(ws_curl);
    return 0;
}

// --- Library Init & Free ---
FluxerClient* fluxer_init(const char *token) {
    FluxerClient *client = calloc(1, sizeof(FluxerClient)); // calloc zero-initializes everything
    client->token = strdup(token);
    client->api_base_url = strdup("https://api.fluxer.app/v1");
    client->gateway_url = strdup("gateway.fluxer.app");

    curl_global_init(CURL_GLOBAL_DEFAULT);
    return client;
}

void fluxer_free(FluxerClient *client) {
    if (!client) return;
    free(client->token);
    free(client->api_base_url);
    free(client->gateway_url);
    free(client);
    curl_global_cleanup();
}
