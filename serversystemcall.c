#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/select.h>

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024

typedef struct {
    struct sockaddr_in addr;
    int sockfd;
    char name[32];
    int active;
} client_t;

client_t *clients[MAX_CLIENTS];
fd_set master_set, read_fds;
int max_fd;

void broadcast_message(char *msg, int sender_sock, char *sender_name) {
    char full_msg[BUFFER_SIZE];
    snprintf(full_msg, BUFFER_SIZE, "[BROADCAST from %s] : %s", sender_name, msg);
    printf("%s\n", full_msg); // Print to server
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && clients[i]->sockfd != sender_sock) {
            send(clients[i]->sockfd, full_msg, strlen(full_msg), 0);
        }
    }
}

void private_message(char *msg, int sender_sock, char *receiver_name, char *sender_name) {
    char full_msg[BUFFER_SIZE];
    snprintf(full_msg, BUFFER_SIZE, "[PRIVATE from %s] : %s", sender_name, msg);
    printf("%s\n", full_msg); // Print to server
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] && strcmp(clients[i]->name, receiver_name) == 0) {
            send(clients[i]->sockfd, full_msg, strlen(full_msg), 0);
            return;
        }
    }
}

void notify_clients(char *msg) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i]) {
            send(clients[i]->sockfd, msg, strlen(msg), 0);
        }
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int server_sock, new_sock;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    char buffer[BUFFER_SIZE];

    server_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (server_sock < 0) {
        perror("Socket creation failed");
        return EXIT_FAILURE;
    }

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(atoi(argv[1]));

    if (bind(server_sock, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Binding failed");
        return EXIT_FAILURE;
    }

    if (listen(server_sock, MAX_CLIENTS) < 0) {
        perror("Listening failed");
        return EXIT_FAILURE;
    }

    printf("Chat server started on port %d\n", atoi(argv[1]));

    FD_ZERO(&master_set);
    FD_SET(server_sock, &master_set);
    max_fd = server_sock;

    while (1) {
        read_fds = master_set;
        if (select(max_fd + 1, &read_fds, NULL, NULL, NULL) < 0) {
            perror("Select failed");
            continue;
        }

        for (int i = 0; i <= max_fd; i++) {
            if (FD_ISSET(i, &read_fds)) {
                if (i == server_sock) {
                    new_sock = accept(server_sock, (struct sockaddr *)&client_addr, &client_len);
                    if (new_sock < 0) {
                        perror("Accept failed");
                        continue;
                    }

                    client_t *cli = (client_t *)malloc(sizeof(client_t));
                    cli->addr = client_addr;
                    cli->sockfd = new_sock;
                    cli->active = 1;
                    recv(new_sock, cli->name, 32, 0);
                    cli->name[31] = '\0'; // Ensure null termination

                    printf("New client connected: %s\n", cli->name);
                    char join_msg[BUFFER_SIZE];
                    snprintf(join_msg, BUFFER_SIZE, "%s has joined the chat.\n", cli->name);
                    notify_clients(join_msg);

                    for (int j = 0; j < MAX_CLIENTS; j++) {
                        if (!clients[j]) {
                            clients[j] = cli;
                            FD_SET(new_sock, &master_set);
                            if (new_sock > max_fd) max_fd = new_sock;
                            break;
                        }
                    }
                } else {
                    memset(buffer, 0, BUFFER_SIZE);
                    int bytes_received = recv(i, buffer, BUFFER_SIZE - 1, 0);
                    if (bytes_received <= 0) {
                        for (int j = 0; j < MAX_CLIENTS; j++) {
                            if (clients[j] && clients[j]->sockfd == i) {
                                printf("Client disconnected: %s\n", clients[j]->name);
                                char leave_msg[BUFFER_SIZE];
                                snprintf(leave_msg, BUFFER_SIZE, "%s has left the chat.\n", clients[j]->name);
                                notify_clients(leave_msg);
                                free(clients[j]);
                                clients[j] = NULL;
                                break;
                            }
                        }
                        close(i);
                        FD_CLR(i, &master_set);
                    } else {
                        buffer[bytes_received] = '\0';  // Ensure null termination

                        // Find sender's name
                        char sender_name[32] = "Unknown";
                        for (int j = 0; j < MAX_CLIENTS; j++) {
                            if (clients[j] && clients[j]->sockfd == i) {
                                strncpy(sender_name, clients[j]->name, 32);
                                sender_name[31] = '\0';  // Ensure null termination
                                break;
                            }
                        }

                        // No longer printing raw message
                        //printf("Received message from client %s: %s\n", sender_name, buffer);

                        if (strncmp(buffer, "BROADCAST", 9) == 0) {
                            broadcast_message(buffer + 10, i, sender_name);
                        } else if (strncmp(buffer, "PRIVATE", 7) == 0) {
                            char *receiver = strtok(buffer + 8, " ");
                            char *msg = strtok(NULL, "");
                            if (receiver && msg) {
                                private_message(msg, i, receiver, sender_name);
                            }
                        }
                    }
                }
            }
        }
    }

    close(server_sock);
    return EXIT_SUCCESS;
}

