#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <pthread.h>
#include <sys/stat.h>

#define namingServerIP "127.0.0.1"
#define clientNSPort 54321
pthread_t receiveThread;

struct ssDetails
{
    int ssport;
    char ssip[16];
};

struct Acknowledgment
{
    int success;
    char command[256];
    char filepath[1024];
};

struct toClient
{
    char buf[11];
};
struct toClient data[10000];

void *connectToStorageServer(void *arg)
{
    struct ssDetails *serverDetails = (struct ssDetails *)arg;

    int clSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (clSocket < 0)
    {
        perror("Error creating TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in serverAddress;
    memset(&serverAddress, 0, sizeof(serverAddress));

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(serverDetails->ssport);
    serverAddress.sin_addr.s_addr = inet_addr(serverDetails->ssip);

    if (connect(clSocket, (struct sockaddr *)&serverAddress, sizeof(serverAddress)) < 0)
    {
        perror("Error connecting to Storage Server");
        close(clSocket);
        exit(EXIT_FAILURE);
    }

    struct toClient c;

    while (1)
    {
        int r = recv(clSocket, &c, sizeof(c), 0);
        if (strcmp(c.buf, "STOP") != 0)
        {
            printf("%s", c.buf);
        }
        else
        {
            printf("\nData received completely\n");
            break;
        }
    }

    close(clSocket);
    return NULL;
}

int main()
{
    int clientSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (clientSocket < 0)
    {
        perror("Error creating Client TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in namingServerAddress;
    memset(&namingServerAddress, 0, sizeof(namingServerAddress));

    namingServerAddress.sin_family = AF_INET;
    namingServerAddress.sin_port = htons(clientNSPort);
    namingServerAddress.sin_addr.s_addr = inet_addr(namingServerIP);

    if (connect(clientSocket, (struct sockaddr *)&namingServerAddress, sizeof(namingServerAddress)) < 0)
    {
        perror("Error connecting to Naming Server");
        close(clientSocket);
        exit(EXIT_FAILURE);
    }

    char stringtoserver[1024];
    bzero(stringtoserver, sizeof(stringtoserver));
    printf("Enter a string to send to Naming server:");
    fgets(stringtoserver, sizeof(stringtoserver), stdin);
    stringtoserver[strcspn(stringtoserver, "\n")] = '\0';

    char stringcopy[1024];
    strcpy(stringcopy, stringtoserver);

    char *token = strtok(stringcopy, " ");

    if (send(clientSocket, stringtoserver, strlen(stringtoserver), 0) < 0)
    {
        perror("Error sending data to NS");
        exit(EXIT_FAILURE);
    }

    struct ssDetails s;
    pthread_t connectionThread;
    if (strcmp(token, "READ") == 0 || strcmp(token, "GETINFO") == 0)
    {
        if (recv(clientSocket, &s, sizeof(s), 0) < 0)
        {
            perror("Error in receiving data from NS");
            exit(EXIT_FAILURE);
        }
        printf("%s %d\n", s.ssip, s.ssport);
        if (s.ssip != NULL && s.ssport != 0)
        {
            if (pthread_create(&connectionThread, NULL, connectToStorageServer, (void *)&s) != 0)
            {
                perror("Error creating connection thread");
                exit(EXIT_FAILURE);
            }
            pthread_join(connectionThread, NULL);
        }
        else{
            token = strtok(NULL, " ");
            printf("Cannot find %s in any of the Storage Server\n", token);
        }
    }
    struct Acknowledgment ack;
    if (strcmp(token, "CREATE") == 0 || strcmp(token, "DELETE") == 0 || strcmp(token, "WRITE") == 0 || strcmp(token, "COPY") == 0)
    {
        if (recv(clientSocket, &ack, sizeof(ack), 0) < 0)
        {
            perror("Error in receiving data from NS");
            exit(EXIT_FAILURE);
        }
        printf("%d %s %s\n", ack.success, ack.command, ack.filepath);

        if (strcmp(ack.command, "CREATE") == 0)
        {
            char path[1024];
            char resultBefore[1024];
            char resultAfter[1024];
            strcpy(path, ack.filepath);
            char *last = strrchr(path, '/');
            if (last != NULL)
            {
                size_t position = last - path;
                strncpy(resultBefore, path, position);
                resultBefore[position] = '\0';
                strcpy(resultAfter, last + 1);
            }
            if (ack.success == 1)
            {
                printf("Created %s at %s successfully\n", resultAfter, resultBefore);
            }
            else
            {
                printf("Cannot create %s at %s\n", resultAfter, resultBefore);
            }
        }
        if (strcmp(ack.command, "DELETE") == 0)
        {
            if (ack.success == 1)
            {
                printf("Deleted %s successfully\n", ack.filepath);
            }
            else
            {
                printf("Cannot delete %s\n", ack.filepath);
            }
        }
        if (strcmp(ack.command, "WRITE") == 0)
        {
            if (ack.success == 1)
            {
                printf("Written at %s successfully\n", ack.filepath);
            }
            else
            {
                printf("Cannot write at %s\n", ack.filepath);
            }
        }
        if (strcmp(ack.command, "COPY") == 0)
        {
            if (ack.success == 1)
            {
                printf("Copied successfully\n");
            }
            else
            {
                printf("Copy failed!\n");
            }
        }
    }
    close(clientSocket);

    return 0;
}