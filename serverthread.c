#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <pthread.h>

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024

typedef struct {
    struct sockaddr_in addr;
    int sockfd;
    char name[32];
    int active;
    pthread_t thread;
} client_t;

client_t *clients[MAX_CLIENTS];
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

void broadcast_message(char *msg, int sender_sock, char *sender_name) {
    char full_msg[BUFFER_SIZE];
    snprintf(full_msg, BUFFER_SIZE, "[BROADCAST from %s]: %s", sender_name, msg);
    
    printf("Broadcast message from %s: %s\n", sender_name, msg); // Print broadcast message
    
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && clients[i]->sockfd != sender_sock) {
            send(clients[i]->sockfd, full_msg, strlen(full_msg), 0);
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

void private_message(char *msg, int sender_sock, char *receiver_name, char *sender_name) {
    char full_msg[BUFFER_SIZE];
    snprintf(full_msg, BUFFER_SIZE, "[PRIVATE from %s]: %s", sender_name, msg);
    
    printf("Private message from %s to %s: %s\n", sender_name, receiver_name, msg); // Print private message
    
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && strcmp(clients[i]->name, receiver_name) == 0) {
            send(clients[i]->sockfd, full_msg, strlen(full_msg), 0);
            pthread_mutex_unlock(&clients_mutex);
            return;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

void notify_clients(char *msg, int exclude_sock) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && clients[i]->sockfd != exclude_sock) {
            send(clients[i]->sockfd, msg, strlen(msg), 0);
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

void *handle_client(void *arg) {
    client_t *cli = (client_t *)arg;
    char buffer[BUFFER_SIZE];

    // Notify others that a new client has joined
    char join_msg[BUFFER_SIZE];
    snprintf(join_msg, BUFFER_SIZE, "%s has joined the chat\n", cli->name);
    notify_clients(join_msg, cli->sockfd);
    printf("New client connected: %s\n", cli->name);
    
    while (1) {
        memset(buffer, 0, BUFFER_SIZE);
        int bytes_received = recv(cli->sockfd, buffer, BUFFER_SIZE, 0);
        if (bytes_received <= 0) {
            // Notify others that the client has left
            char leave_msg[BUFFER_SIZE];
            snprintf(leave_msg, BUFFER_SIZE, "%s has left the chat\n", cli->name);
            notify_clients(leave_msg, cli->sockfd);
            printf("Client disconnected: %s\n", cli->name);

            close(cli->sockfd);
            pthread_mutex_lock(&clients_mutex);
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i] == cli) {
                    clients[i] = NULL;
                    break;
                }
            }
            pthread_mutex_unlock(&clients_mutex);
            free(cli);
            pthread_exit(NULL);
        }
        buffer[strcspn(buffer, "\n")] = 0;

        if (strncmp(buffer, "BROADCAST", 9) == 0) {
            broadcast_message(buffer + 10, cli->sockfd, cli->name);
        } else if (strncmp(buffer, "PRIVATE", 7) == 0) {
            char *receiver = strtok(buffer + 8, " ");
            char *msg = strtok(NULL, "");
            if (receiver && msg) private_message(msg, cli->sockfd, receiver, cli->name);
        }
    }
    return NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int server_sock = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(atoi(argv[1]));

    bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr));
    listen(server_sock, MAX_CLIENTS);

    printf("Chat server started on port %d\n", atoi(argv[1]));
    
    while (1) {
        int new_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);
        if (new_sock < 0) continue;
        
        client_t *cli = (client_t *)malloc(sizeof(client_t));
        cli->addr = client_addr;
        cli->sockfd = new_sock;
        cli->active = 1;
        recv(new_sock, cli->name, 32, 0);
        
        pthread_mutex_lock(&clients_mutex);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i]) {
                clients[i] = cli;
                pthread_create(&cli->thread, NULL, handle_client, (void *)cli);
                break;
            }
        }
        pthread_mutex_unlock(&clients_mutex);
    }
    close(server_sock);
    return EXIT_SUCCESS;
}

