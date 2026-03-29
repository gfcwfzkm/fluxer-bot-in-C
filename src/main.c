#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fluxer.h"

#define BOT_TOKEN_STRLEN    63      // Fluxers bot tokens seem to be 63 characters long

// Our custom event handler
void handle_message(FluxerClient *client, const char *channel_id, const char *content) {
    printf("[Bot] Received message in channel %s: %s\n", channel_id, content);
    
    // Basic Ping-Pong logic
    if (strcmp(content, "!ping") == 0) {
        printf("[Bot] Replying with pong...\n");
        fluxer_send_message(client, channel_id, "pong!");
    }

    if ((strstr(content, "dragon") != NULL)) {
        printf("[Bot] Stinky lizard detected! \n");
        fluxer_send_message(client, channel_id, "Stinky lizard!");
    }
}

int main() {
    char            bot_token[BOT_TOKEN_STRLEN+1] = {0};
    FILE            *fp;
    size_t          ret;
    FluxerClient    *bot;

    fp = fopen("BOT_TOKEN.secret", "r");
    // Whoopsy happend?
    if (NULL == fp){
        perror("Could not open bot token file");
        exit(EXIT_FAILURE);
    }

    ret = fread(bot_token, sizeof(char), BOT_TOKEN_STRLEN, fp);
    if (ret != BOT_TOKEN_STRLEN) {
        fprintf(stderr, "Expected BOT_TOKEN contents to be %u characters but got %zu!\r\n", BOT_TOKEN_STRLEN, ret);
        exit(EXIT_FAILURE);
    }

    fclose(fp);

    // Initialize the library with your Fluxer token
    bot = fluxer_init(bot_token);
    
    // Register our event callback
    bot->on_message_create = handle_message;
    
    // Connect to the gateway (this will block and listen)
    printf("Starting Fluxer C Bot...\n");
    fluxer_connect(bot);
    
    // Cleanup
    fluxer_free(bot);
    return 0;
}
