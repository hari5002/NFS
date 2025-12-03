#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <pthread.h>
#include <sys/stat.h>

#define namingServerPort 12345
#define clientNSPort 54321
#define namingServerIP "127.0.0.1"
#define maxStorageServers 10000

struct StorageServer
{
    char path[1024];
    char ip[16];
    int nmPort;
    int clientPort;
    char accessiblePaths[4096];
};

struct RegisteredStorageServer
{
    int serverID;
    char thispath[1024];
    char ip[16];
    int nmPort;
    int clientPort;
    char **accessiblePaths;
    int numofapaths;
};

struct Acknowledgment
{
    int success;
    char command[256];
    char filepath[1024];
};

struct ssDetails
{
    int ssport;
    char ssip[16];
};

struct clientstoring
{
    char request[1024];
    char ip[16];
    int port;
};

struct ssstoring
{
    char ip[16];
    int port;
    struct Acknowledgment a;
};

struct RegisteredStorageServer regss[maxStorageServers];
struct clientstoring c[10000];
struct ssstoring ss[10000];
int storageServerCount = 1;
pthread_t clientThread, storageThread;
pthread_mutex_t lock;
struct Acknowledgment toc;
struct Acknowledgment toce;

#define HASH_MAP_SIZE 1000 // Define the size of the hash map
// Define a structure for the hash map node
struct HashMapNode
{
    char path[1024];
    int storageServerID;
    struct HashMapNode *next;
};

// Define the hash map itself
struct HashMap
{
    struct HashMapNode *nodes[HASH_MAP_SIZE];
};

struct HashMap hashMap;

// Initialize the hash map
void initHashMap()
{
    for (int i = 0; i < HASH_MAP_SIZE; ++i)
    {
        hashMap.nodes[i] = NULL;
    }
}

// Hash function to get the index for a given path
int hashFunction(char *path)
{
    // Implement your hash function (can be simple or complex)
    // For example, a basic hash function that sums ASCII values of characters
    int sum = 0;
    for (int i = 0; path[i] != '\0'; ++i)
    {
        sum += (int)path[i];
    }
    return sum % HASH_MAP_SIZE;
}

// Function to insert a path and its associated storage server ID into the hash map
void insertIntoHashMap(char *path, int serverID)
{
    int index = hashFunction(path);
    struct HashMapNode *newNode = (struct HashMapNode *)malloc(sizeof(struct HashMapNode));
    if (newNode == NULL)
    {
        // Handle memory allocation error
        return;
    }
    strcpy(newNode->path, path);
    newNode->storageServerID = serverID;
    newNode->next = NULL;

    if (hashMap.nodes[index] == NULL)
    {
        hashMap.nodes[index] = newNode;
    }
    else
    {
        // Handle collisions by chaining (adding at the beginning)
        newNode->next = hashMap.nodes[index];
        hashMap.nodes[index] = newNode;
    }
}

// Function to search for a path in the hash map and return the associated storage server ID
int searchInHashMap(char *path)
{
    int index = hashFunction(path);
    struct HashMapNode *current = hashMap.nodes[index];
    while (current != NULL)
    {
        if (strcmp(current->path, path) == 0)
        {
            return current->storageServerID;
        }
        current = current->next;
    }
    return -1; // Not found
}

int searchStorageServer(char *path)
{
    searchInHashMap(path);
}

// Function to remove a path from the hash map
void removePathFromHashMap(char *path, int serverID)
{
    int index = hashFunction(path);
    struct HashMapNode *current = hashMap.nodes[index];
    struct HashMapNode *prev = NULL;

    while (current != NULL)
    {
        if (strcmp(current->path, path) == 0 && current->storageServerID == serverID)
        {
            if (prev == NULL)
            {
                // The node to be removed is the head of the list
                hashMap.nodes[index] = current->next;
            }
            else
            {
                prev->next = current->next;
            }
            free(current);
            return; // Found and removed the node
        }
        prev = current;
        current = current->next;
    }
    // Path not found in the hash map
}

// int searchStorageServer(char *path)
// {
//     int found = 0;
//     for (int i = 1; i < storageServerCount; i++)
//     {
//         for (int j = 0; j < regss[i].numofapaths; j++)
//         {
//             if (strcmp(path, regss[i].accessiblePaths[j]) == 0)
//             {
//                 found = 1;
//                 printf("Path found on Storage Server %d\n", i);
//                 break;
//             }
//         }
//         if (found == 1)
//         {
//             return i;
//             break;
//         }
//     }
//     return -1;
// }

void sendToStorageServer(char *str, int ssnum)
{
    int nmssnew = socket(AF_INET, SOCK_STREAM, 0);
    struct Acknowledgment ack;
    char strcopy[1024];
    if (nmssnew < 0)
    {
        perror("Error creating Naming Server TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in storageServerAddress;
    memset(&storageServerAddress, 0, sizeof(storageServerAddress));
    storageServerAddress.sin_family = AF_INET;
    storageServerAddress.sin_port = htons(regss[ssnum].nmPort);
    storageServerAddress.sin_addr.s_addr = inet_addr(regss[ssnum].ip);

    if (connect(nmssnew, (struct sockaddr *)&storageServerAddress, sizeof(storageServerAddress)) < 0)
    {
        perror("Error connecting to Storage Server");
        close(nmssnew);
        exit(EXIT_FAILURE);
    }

    strcpy(strcopy, str);
    if (send(nmssnew, str, 1024, 0) < 0)
    {
        perror("Error sending data to Storage Server");
        exit(EXIT_FAILURE);
    }

    char *token = strtok(strcopy, " ");

    if (!strcmp(token, "CREATE") || !strcmp(token, "DELETE") || !strcmp(token, "WRITE") || !strcmp(token, "CREATE"))
    {
        if (recv(nmssnew, &ack, sizeof(ack), 0) < 0)
        {
            perror("Error receiving data from Storage Server");
            exit(EXIT_FAILURE);
        }
        printf("ACK - %d %s %s\tIP - %s\tPort - %d\n", ack.success, ack.command, ack.filepath, regss[ssnum].ip, regss[ssnum].nmPort);

        strcpy(toc.command, ack.command);
        toc.success = ack.success;
        strcpy(toc.filepath, ack.filepath);

        // pthread_mutex_lock(&lock);
        // printf("%d\t", msgscount);
        // m[msgscount].port = regss[ssnum].nmPort;
        // strcpy(m[msgscount].ip, regss[ssnum].ip);
        // m[msgscount].ss = ack;
        // memset(m[msgscount].request, 0, sizeof(m[msgscount].request));
        // printf("%s %d %d %s\n", m[msgscount].ip, m[msgscount].port, m[msgscount].ss.success, m[msgscount].ss.command);
        // msgscount++;
        // pthread_mutex_unlock(&lock);

        if (strcmp(ack.command, "CREATE") == 0)
        {
            if (ack.success == 1)
            {
                int serverID;
                char path_to_search[1024];
                strcpy(path_to_search, ack.filepath);
                char *last_slash = strrchr(path_to_search, '/');
                if (last_slash != NULL)
                {
                    *last_slash = '\0';
                    serverID = searchStorageServer(path_to_search);
                }
                if (serverID != -1)
                {
                    regss[serverID].accessiblePaths = realloc(regss[serverID].accessiblePaths, (regss[serverID].numofapaths + 1) * sizeof(char *));
                    regss[serverID].accessiblePaths[regss[serverID].numofapaths] = malloc(strlen(ack.filepath) + 1);
                    strcpy(regss[serverID].accessiblePaths[regss[serverID].numofapaths], ack.filepath);
                    regss[serverID].numofapaths++;
                    insertIntoHashMap(ack.filepath, serverID);
                    printf("Added new accessible path: %s\n", ack.filepath);
                }
                else
                {
                    // fprintf(stderr, "Path is not accessible in any Storage server\n");
                }
            }
        }

        if (strcmp(ack.command, "DELETE") == 0)
        {
            if (ack.success == 1)
            {
                int serverID = searchStorageServer(ack.filepath);
                if (serverID != -1)
                {
                    int pathIndex = -1;
                    for (int i = 0; i < regss[serverID].numofapaths; i++)
                    {
                        if (strcmp(regss[serverID].accessiblePaths[i], ack.filepath) == 0)
                        {
                            pathIndex = i;
                            break;
                        }
                    }
                    if (pathIndex != -1)
                    {
                        free(regss[serverID].accessiblePaths[pathIndex]);
                        for (int i = pathIndex; i < regss[serverID].numofapaths - 1; i++)
                        {
                            regss[serverID].accessiblePaths[i] = regss[serverID].accessiblePaths[i + 1];
                        }
                        regss[serverID].numofapaths--;
                        int removedServerID = searchInHashMap(ack.filepath);
                        if (removedServerID != -1)
                        {
                            removePathFromHashMap(ack.filepath, removedServerID);
                        }
                        printf("Deleted accessible path: %s\n", ack.filepath);
                    }
                    else
                    {
                        fprintf(stderr, "Path not found in accessible paths of Storage server\n");
                    }
                }
                else
                {
                    fprintf(stderr, "Path is not accessible in any Storage server\n");
                }
            }
        }

        if (ack.success == 1 && strcmp(ack.command, "COPY") == 0)
        {
            char *token;
            char sourcePath[1024], destPath[1024];
            int tokenCount = 0;
            char filepath_copy[1024];
            strcpy(filepath_copy, ack.filepath);

            // Tokenize the ack.filepath to get source and destination paths
            token = strtok(filepath_copy, ",");
            while (token != NULL && tokenCount < 2)
            {
                if (tokenCount == 0)
                {
                    strcpy(sourcePath, token);
                }
                else if (tokenCount == 1)
                {
                    strcpy(destPath, token);
                }
                tokenCount++;
                token = strtok(NULL, ",");
            }

            int sourceServerID = searchStorageServer(sourcePath);
            int destServerID = searchStorageServer(destPath);

            if (sourceServerID != -1 && destServerID != -1)
            {
                // Send the COPY command to the destination storage server

                // Update the destination storage server's accessible paths with the new copied path
                regss[destServerID].accessiblePaths = realloc(regss[destServerID].accessiblePaths, (regss[destServerID].numofapaths + 1) * sizeof(char *));
                regss[destServerID].accessiblePaths[regss[destServerID].numofapaths] = malloc(strlen(destPath) + 1);
                strcpy(regss[destServerID].accessiblePaths[regss[destServerID].numofapaths], destPath);
                regss[destServerID].numofapaths++;
                printf("Added new accessible path %s to Storage Server %d\n", destPath, destServerID);
            }
            else
            {
                fprintf(stderr, "Source or destination path is not accessible in any Storage server\n");
            }
        }
    }

    close(nmssnew);
}

void *clientConnectionHandler(void *arg)
{
    char stringfromclient[1024];
    char clientcopy[1024];
    char clientcopy1[1024];
    int tokencount;

    int nscSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (nscSocket < 0)
    {
        perror("Error creating TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in clientAddress;
    memset(&clientAddress, 0, sizeof(clientAddress));
    clientAddress.sin_family = AF_INET;
    clientAddress.sin_port = htons(clientNSPort);
    clientAddress.sin_addr.s_addr = inet_addr(namingServerIP);

    if (bind(nscSocket, (struct sockaddr *)&clientAddress, sizeof(clientAddress)) < 0)
    {
        perror("Error binding Naming Server client socket");
        close(nscSocket);
        exit(EXIT_FAILURE);
    }

    if (listen(nscSocket, SOMAXCONN) < 0)
    {
        perror("Error listening on Naming Server client socket");
        close(nscSocket);
        exit(EXIT_FAILURE);
    }

    printf("Naming Server initialized and listening for Clients on port %d\n", clientNSPort);

    while (1)
    {
        int clientSocket = accept(nscSocket, NULL, NULL);
        if (clientSocket < 0)
        {
            perror("Error accepting Client connection");
            continue;
        }

        bzero(stringfromclient, sizeof(stringfromclient));
        if (recv(clientSocket, stringfromclient, sizeof(stringfromclient), 0) < 0)
        {
            perror("Error receiving data from Client");
            continue;
        }

        strcpy(clientcopy, stringfromclient);
        strcpy(clientcopy1, stringfromclient);
        char **clienttokens = NULL;
        tokencount = 0;

        // pthread_mutex_lock(&lock);
        // printf("%d\t", msgscount);
        // m[msgscount].port = clientNSPort;
        // strcpy(m[msgscount].ip, namingServerIP);
        // strcpy(m[msgscount].request, stringfromclient);
        // memset(&m[msgscount], 0, sizeof(struct Acknowledgment));
        // printf("%s %d %s\n", m[msgscount].ip, m[msgscount].port, m[msgscount].request);
        // msgscount++;
        // pthread_mutex_unlock(&lock);

        printf("From Client - %s\tIP - %s\tPort - %d\n", stringfromclient, namingServerIP, clientNSPort);

        char *token = strtok(clientcopy, " ");
        while (token != NULL)
        {
            clienttokens = realloc(clienttokens, (tokencount + 1) * sizeof(char *));
            clienttokens[tokencount] = malloc(strlen(token) + 1);
            strcpy(clienttokens[tokencount], token);
            tokencount++;
            token = strtok(NULL, " ");
        }

        if (strcmp(clienttokens[0], "CREATE") == 0)
        {
            char path_to_search[1024];
            strcpy(path_to_search, clienttokens[1]);
            char *last_slash = strrchr(path_to_search, '/');
            if (last_slash != NULL)
            {
                *last_slash = '\0';
                printf("Path before the last slash: %s\n", path_to_search);
                int serverid = searchStorageServer(path_to_search);
                if (serverid != -1)
                {
                    sendToStorageServer(clientcopy1, serverid);
                    send(clientSocket, &toc, sizeof(toc), 0);
                }
                else
                {
                    fprintf(stderr, "Parent path is not accessible in any of the Storage server\n");
                    strcpy(toce.command, "CREATE");
                    toce.success = 0;
                    strcpy(toce.filepath, clienttokens[1]);
                    send(clientSocket, &toce, sizeof(toce), 0);
                }
            }
        }
        else if (strcmp(clienttokens[0], "DELETE") == 0)
        {
            char path_to_search[1024];
            strcpy(path_to_search, clienttokens[1]);
            int serverid = searchStorageServer(path_to_search);
            if (serverid != -1)
            {
                sendToStorageServer(clientcopy1, serverid);
                send(clientSocket, &toc, sizeof(toc), 0);
            }
            else
            {
                fprintf(stderr, "Path is not accessible in any of the Storage server\n");
                strcpy(toce.command, "DELETE");
                toce.success = 0;
                strcpy(toce.filepath, clienttokens[1]);
                send(clientSocket, &toce, sizeof(toce), 0);
            }
        }
        else if (strcmp(clienttokens[0], "COPY") == 0)
        {
            int id1;
            int id2;
            struct ssDetails s;
            id1 = searchStorageServer(clienttokens[1]);
            id2 = searchStorageServer(clienttokens[2]);
            if (id1 != -1)
            {
                printf("found1\n");
            }
            if (id2 != -1)
            {
                printf("found2\n");
            }
            char cup1[4096];

            strcpy(cup1, "COPY");
            strcat(cup1, " ");
            strcat(cup1, regss[id1].thispath);
            strcat(cup1, clienttokens[1]);
            strcat(cup1, " ");
            strcat(cup1, clienttokens[2]);
            if (id1 != -1 && id2 != -1)
            {
                sendToStorageServer(cup1, id2);
                send(clientSocket, &toc, sizeof(toc), 0);
            }
            else{
                strcpy(toce.command, "COPY");
                toce.success = 0;
                strcpy(toce.filepath, cup1);
                send(clientSocket, &toce, sizeof(toce), 0);
            }
        }
        else if (strcmp(clienttokens[0], "READ") == 0)
        {
            struct ssDetails s;
            char path_to_search[1024];
            strcpy(path_to_search, clienttokens[1]);
            int serverid = searchStorageServer(path_to_search);
            if (serverid != -1)
            {
                sendToStorageServer(clientcopy1, serverid);
                strcpy(s.ssip, regss[serverid].ip);
                s.ssport = regss[serverid].clientPort;
                send(clientSocket, &s, sizeof(s), 0);
            }
            else
            {
                fprintf(stderr, "Path is not accessible in any of the Storage server\n");
                memset(s.ssip, 0, sizeof(s.ssip));
                s.ssport = 0;
                send(clientSocket, &s, sizeof(s), 0);
            }
        }

        else if (strcmp(clienttokens[0], "WRITE") == 0)
        {
            struct ssDetails s;
            char path_to_search[1024];
            strcpy(path_to_search, clienttokens[1]);
            int serverid = searchStorageServer(path_to_search);
            if (serverid != -1)
            {
                sendToStorageServer(clientcopy1, serverid);
                send(clientSocket, &toc, sizeof(toc), 0);
            }
            else
            {
                fprintf(stderr, "Path is not accessible in any of the Storage server\n");
                strcpy(toce.command, "WRITE");
                toce.success = 0;
                strcpy(toce.filepath, clienttokens[1]);
                send(clientSocket, &toce, sizeof(toce), 0);
            }
        }
        else if (strcmp(clienttokens[0], "GETINFO") == 0)
        {
            struct ssDetails s;
            char path_to_search[1024];
            strcpy(path_to_search, clienttokens[1]);
            int serverid = searchStorageServer(path_to_search);
            if (serverid != -1)
            {
                sendToStorageServer(clientcopy1, serverid);
                strcpy(s.ssip, regss[serverid].ip);
                s.ssport = regss[serverid].clientPort;
                send(clientSocket, &s, sizeof(s), 0);
            }
            else
            {
                fprintf(stderr, "Path is not accessible in any of the Storage server\n");
                memset(s.ssip, 0, sizeof(s.ssip));
                s.ssport = 0;
                send(clientSocket, &s, sizeof(s), 0);
            }
        }

        close(clientSocket);
    }

    return NULL;
}

void *storageServerConnectionHandler(void *arg)
{
    int namingServerSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (namingServerSocket < 0)
    {
        perror("Error creating TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in namingServerAddress;
    memset(&namingServerAddress, 0, sizeof(namingServerAddress));
    namingServerAddress.sin_family = AF_INET;
    namingServerAddress.sin_port = htons(namingServerPort);
    namingServerAddress.sin_addr.s_addr = inet_addr(namingServerIP);

    if (bind(namingServerSocket, (struct sockaddr *)&namingServerAddress, sizeof(namingServerAddress)) < 0)
    {
        perror("Error binding Naming Server Storage server socket");
        close(namingServerSocket);
        exit(EXIT_FAILURE);
    }

    if (listen(namingServerSocket, SOMAXCONN) < 0)
    {
        perror("Error listening on Naming Server Storage server socket");
        close(namingServerSocket);
        exit(EXIT_FAILURE);
    }

    printf("Naming Server initialized and listening for Storage servers on port %d\n", namingServerPort);

    while (1)
    {
        int storageServerSocket = accept(namingServerSocket, NULL, NULL);
        if (storageServerSocket < 0)
        {
            perror("Error accepting Storage Server connection");
            continue;
        }

        if (storageServerCount < maxStorageServers)
        {
            struct StorageServer ss;
            if (recv(storageServerSocket, &ss, sizeof(ss), 0) < 0)
            {
                perror("Error receiving data from Storage Server");
                continue;
            }
            else
            {
                regss[storageServerCount].accessiblePaths = NULL;
                strcpy(regss[storageServerCount].thispath, ss.path);
                regss[storageServerCount].serverID = storageServerCount;
                strcpy(regss[storageServerCount].ip, ss.ip);
                regss[storageServerCount].nmPort = ss.nmPort;
                regss[storageServerCount].clientPort = ss.clientPort;
                char recvap[4096];
                strcpy(recvap, ss.accessiblePaths);
                printf("%s\n", ss.accessiblePaths);
                int count = 0;
                char *token = strtok(recvap, ",");
                while (token != NULL)
                {
                    regss[storageServerCount].accessiblePaths = realloc(regss[storageServerCount].accessiblePaths, (count + 1) * sizeof(char *));
                    regss[storageServerCount].accessiblePaths[count] = malloc(strlen(token) + 1);
                    strcpy(regss[storageServerCount].accessiblePaths[count], token);
                    count++;
                    token = strtok(NULL, ",");
                }
                regss[storageServerCount].numofapaths = count;

                printf("Received data from Storage Server %d:\n", storageServerCount);
                printf("IP: %s\n", regss[storageServerCount].ip);
                printf("Port for NM Connection: %d\n", regss[storageServerCount].nmPort);
                printf("Port for Client Connection: %d\n", regss[storageServerCount].clientPort);
                printf("%s\n", regss[storageServerCount].thispath);
                printf("Accessible Paths:\n");
                for (int i = 0; i < count; i++)
                {
                    insertIntoHashMap(regss[storageServerCount].accessiblePaths[i], storageServerCount);
                    printf("%s\n", regss[storageServerCount].accessiblePaths[i]);
                }
                printf("No.of Accessible paths - %d\n", regss[storageServerCount].numofapaths);

                storageServerCount++;
            }
        }
        else
        {
            printf("Maximum number of Storage Servers reached. Ignoring new connections.\n");
        }

        close(storageServerSocket);
    }

    return NULL;
}

int main()
{
    initHashMap();
    if (pthread_create(&clientThread, NULL, clientConnectionHandler, NULL) != 0)
    {
        perror("Error creating Client connection handler thread");
        exit(EXIT_FAILURE);
    }

    if (pthread_create(&storageThread, NULL, storageServerConnectionHandler, NULL) != 0)
    {
        perror("Error creating Storage server connection handler thread");
        exit(EXIT_FAILURE);
    }

    pthread_join(clientThread, NULL);
    pthread_join(storageThread, NULL);

    return 0;
}