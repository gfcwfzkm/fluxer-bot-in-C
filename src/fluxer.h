#ifndef FLUXER_H
#define FLUXER_H

typedef struct FluxerClient FluxerClient;

// Define the structure of our Fluxer client
struct FluxerClient {
    char *token;
    char *api_base_url;
    char *gateway_url;

    int identify_sent;
    
    // Event Callbacks
    void (*on_message_create)(FluxerClient *client, const char *channel_id, const char *content);
};

// Library API
FluxerClient* fluxer_init(const char *token);
void fluxer_free(FluxerClient *client);

// Gateway connection (Blocking)
int fluxer_connect(FluxerClient *client);

// REST API Actions
int fluxer_send_message(FluxerClient *client, const char *channel_id, const char *content);

#endif // FLUXER_H
