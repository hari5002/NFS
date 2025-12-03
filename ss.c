#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <pthread.h>
#include <sys/stat.h>
#include <dirent.h>



#define namingServerPort 12345
#define namingServerIP "127.0.0.1"
pthread_t connectionThread;
pthread_t receiveThread;
char toclient[10000] = {'\0'};

struct StorageServer
{
    char thispath[1024];
    char ip[16];
    int nmPort;
    int clientPort;
    char accessiblePaths[1024];
};

struct nmssdata
{
    int nmssp;
    char ssip[16];
};

struct ssclientdata
{
    int ssclientp;
    char ssip[16];
};

struct Acknowledgment
{
    int success;
    char command[256];
    char filepath[1024];
};

struct Acknowledgment ac;

struct toClient
{
    char buf[11];
};
struct toClient data[10000];

int copyFileOrDirectory(const char *source, const char *destination) {
    struct stat sourceStat, destStat;

    if (lstat(source, &sourceStat) == -1) {
        perror("Error getting source file/directory information");
        return 0;
    }

    if (lstat(destination, &destStat) == -1) {
        perror("Error getting destination file/directory information");
        return 0;
    }

    if (S_ISDIR(sourceStat.st_mode)) {
        // Source is a directory
        if (!S_ISDIR(destStat.st_mode)) {
            fprintf(stderr, "Destination is not a directory\n");
            return 0;
        }

        DIR *dir = opendir(source);
        if (dir == NULL) {
            perror("Error opening source directory");
            return 0;
        }

        int result = 1;
        struct dirent *entry;
        char srcPath[1024];
        char destPath[1024];

        while ((entry = readdir(dir)) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
                continue;
            }

            snprintf(srcPath, sizeof(srcPath), "%s/%s", source, entry->d_name);
            snprintf(destPath, sizeof(destPath), "%s/%s", destination, entry->d_name);

            if (!copyFileOrDirectory(srcPath, destPath)) {
                result = 0;
                break;
            }
        }

        closedir(dir);
        return result;
    } else {
        // Source is a file
        FILE *sourceFile, *destFile;
        char ch;

        sourceFile = fopen(source, "r");
        if (sourceFile == NULL) {
            perror("Error opening source file");
            return 0;
        }

        if (S_ISDIR(destStat.st_mode)) {
            // Destination is a directory, copy file to that directory
            char destFilePath[1024];
            snprintf(destFilePath, sizeof(destFilePath), "%s/%s", destination, strrchr(source, '/') + 1);

            destFile = fopen(destFilePath, "w");
            if (destFile == NULL) {
                fclose(sourceFile);
                perror("Error creating destination file");
                return 0;
            }

            while ((ch = fgetc(sourceFile)) != EOF) {
                fputc(ch, destFile);
            }

            fclose(destFile);
        } else {
            // Destination is a file, copy contents to that file
            destFile = fopen(destination, "w");
            if (destFile == NULL) {
                fclose(sourceFile);
                perror("Error creating destination file");
                return 0;
            }

            while ((ch = fgetc(sourceFile)) != EOF) {
                fputc(ch, destFile);
            }

            fclose(destFile);
        }

        fclose(sourceFile);
        printf("File copied successfully from %s to %s\n", source, destination);
        return 1;
    }
}

void *cconnectionHandler(void *arg)
{
    struct ssclientdata *ssc = (struct ssclientdata *)arg;
    int ssocket = socket(AF_INET, SOCK_STREAM, 0);
    if (ssocket < 0)
    {
        perror("Error creating TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in ssAddress;
    memset(&ssAddress, 0, sizeof(ssAddress));

    ssAddress.sin_family = AF_INET;
    ssAddress.sin_port = htons(ssc->ssclientp);
    ssAddress.sin_addr.s_addr = inet_addr(ssc->ssip);

    if (bind(ssocket, (struct sockaddr *)&ssAddress, sizeof(ssAddress)) < 0)
    {
        perror("Error binding Storage Server socket");
        close(ssocket);
        exit(EXIT_FAILURE);
    }

    if (listen(ssocket, SOMAXCONN) < 0)
    {
        perror("Error listening on Storage Server socket");
        close(ssocket);
        exit(EXIT_FAILURE);
    }

    printf("Storage Server initialized and listening on port %d\n", ssc->ssclientp);

    while (1)
    {
        int nmsocket = accept(ssocket, NULL, NULL);
        if (nmsocket < 0)
        {
            perror("Error in accepting client sockets");
            close(ssocket);
            exit(EXIT_FAILURE);
        }
        size_t i;
        for (i = 0; i < sizeof(data) / sizeof(data[0]); i++)
        {
            int s = send(nmsocket, &data[i], sizeof(data[i]), 0);
            if (strcmp(data[i].buf, "STOP") == 0)
            {
                break;
            }
            if (s < 0)
            {
                perror("Error sending data to client");
                close(nmsocket);
                close(ssocket);
                exit(EXIT_FAILURE);
            }
        }
    }

    close(ssocket);

    return NULL;
}

int deleteFileFolder(const char *folderPath)
{
    DIR *dir;
    struct dirent *entry;
    struct stat statbuf;

    if (stat(folderPath, &statbuf) != 0)
    {
        perror("Error getting file/directory information");
        return 0;
    }

    if (S_ISREG(statbuf.st_mode))
    { // Check if it's a regular file
        if (remove(folderPath) == 0)
        {
            printf("%s deleted successfully\n", folderPath);
            return 1;
        }
    }
    else if ((dir = opendir(folderPath)) == NULL)
    {
        perror("Error opening directory");
        return 0; // Return 0 indicating failure
    }

    while ((entry = readdir(dir)) != NULL)
    {
        char fullPath[1024];
        sprintf(fullPath, "%s/%s", folderPath, entry->d_name);

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
        {
            continue;
        }

        if (lstat(fullPath, &statbuf) == -1)
        {
            perror("Error getting file status");
            return 0; // Return 0 indicating failure
        }

        if (S_ISDIR(statbuf.st_mode))
        {
            // Recursive call for subdirectories
            if (!deleteFileFolder(fullPath))
            {
                return 0; // Return 0 indicating failure
            }
        }
        else
        {
            // Delete regular files
            if (remove(fullPath) == -1)
            {
                perror("Error deleting file or directory");
                return 0; // Return 0 indicating failure
            }
        }
    }

    closedir(dir);

    // Delete the empty directory
    if (rmdir(folderPath) == -1)
    {
        perror("Error deleting directory");
        return 0; // Return 0 indicating failure
    }

    return 1; // Return 1 indicating success
}

int createFileFolder(const char *path)
{
    char pathcopy[1024];
    char parentfolder[1024];
    strcpy(pathcopy, path);
    char *par = strrchr(pathcopy, '/');
    if (par != NULL)
    {
        size_t length = par - pathcopy;
        strncpy(parentfolder, pathcopy, length);
        parentfolder[length] = '\0';
    }
    else
    {
        strcpy(parentfolder, pathcopy);
    }
    if (strstr(path, ".") != NULL)
    {
        FILE *file = fopen(path, "w");
        if (file != NULL)
        {
            printf("File created successfully at path: %s\n", parentfolder);
            fclose(file);
            return 1;
        }
        else
        {
            fprintf(stderr, "Error creating file at %s\n", parentfolder);
            return 0;
        }
    }
    else
    {
        int status = mkdir(path, 0777);
        if (!status)
        {
            printf("Directory created successfully at path : %s\n", parentfolder);
            return 1;
        }
        else
        {
            fprintf(stderr, "Error creating directory at %s\n", parentfolder);
            return 0;
        }
    }
}

int readFile(const char *path)
{
    FILE *file = fopen(path, "r");
    if (file != NULL)
    {
        char buffer[4096];
        size_t totalRead = 0;
        while (totalRead < 100000 && fgets(data[totalRead].buf, sizeof(data[totalRead].buf), file) != NULL)
        {
            size_t len = strlen(data[totalRead].buf);
            if (len > 0 && data[totalRead].buf[len - 1] == '\n')
            {
                data[totalRead].buf[len - 1] = '\0';
                len--;
            }
            totalRead++;
        }
        strncpy(data[totalRead].buf, "STOP", sizeof(data[totalRead].buf) - 1);
        data[totalRead].buf[sizeof(data[totalRead].buf) - 1] = '\0';

        if (feof(file))
        {
            printf("End of file reached\n");
            return 1;
        }
        else if (ferror(file))
        {
            perror("Error reading file");
            return 0;
        }
        fclose(file);
    }
    else
    {
        perror("File doesnot exists");
        ac.success = 0;
        return 0;
    }
}

int hasWritePermissions(const char *path)
{
    if (access(path, W_OK) == 0)
    {
        return 1; // Path has write permissions
    }
    else
    {
        return 0; // Path does not have write permissions
    }
}

int writeToFile(const char *path, const char *data)
{
    if (data != NULL)
    {
        if (!hasWritePermissions(path))
        {
            printf("No write permissions for file: %s\n", path);
            return 0;
        }
        FILE *file = fopen(path, "a");
        if (file != NULL)
        {
            fprintf(file, "%s", data);
            fclose(file);
            printf("Content written to file: %s\n", path);
            return 1;
        }
        else
        {
            perror("Error writing to file");
            return 0;
        }
    }
    else
    {
        printf("No content provided for writing.\n");
        return 0;
    }
}

int getInfo(const char *path)
{
    struct stat file_stat;
    if (stat(path, &file_stat) == 0)
    {
        printf("File Information for: %s\n", path);

        char permissions[11];
        permissions[0] = (S_ISDIR(file_stat.st_mode)) ? 'd' : '-';
        permissions[1] = (file_stat.st_mode & S_IRUSR) ? 'r' : '-';
        permissions[2] = (file_stat.st_mode & S_IWUSR) ? 'w' : '-';
        permissions[3] = (file_stat.st_mode & S_IXUSR) ? 'x' : '-';
        permissions[4] = (file_stat.st_mode & S_IRGRP) ? 'r' : '-';
        permissions[5] = (file_stat.st_mode & S_IWGRP) ? 'w' : '-';
        permissions[6] = (file_stat.st_mode & S_IXGRP) ? 'x' : '-';
        permissions[7] = (file_stat.st_mode & S_IROTH) ? 'r' : '-';
        permissions[8] = (file_stat.st_mode & S_IWOTH) ? 'w' : '-';
        permissions[9] = (file_stat.st_mode & S_IXOTH) ? 'x' : '-';
        permissions[10] = '\0';

        printf("File Permissions (ls -l format): %s\n", permissions);
        printf("File Size: %ld bytes\n", file_stat.st_size);
        snprintf(toclient, sizeof(toclient), "File Permissions (ls -l format): %s\nFile Size: %ld bytes\n", permissions, file_stat.st_size);
        size_t inputLength = strlen(toclient);
        size_t numBlocks = (inputLength + 9) / 10;
        for (size_t i = 0; i < numBlocks; i++)
        {
            size_t blockLength = (i == numBlocks - 1) ? (inputLength % 10) : 10;
            strncpy(data[i].buf, toclient + i * 10, blockLength);
            data[i].buf[blockLength] = '\0';
        }
        strncpy(data[numBlocks].buf, "STOP", sizeof(data[numBlocks].buf) - 1);
        data[numBlocks].buf[sizeof(data[numBlocks].buf) - 1] = '\0';
        return 1;
    }
    else
    {
        perror("Error getting file information");
        return 0;
    }
}

void *receiveCommand(void *arg)
{
    struct nmssdata *ns = (struct nmssdata *)arg;
    int nmsocket;
    int ack;
    char commfromnm[1024];

    int ssocket = socket(AF_INET, SOCK_STREAM, 0);
    if (ssocket < 0)
    {
        perror("Error creating Storage Server TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in ssAddress;
    memset(&ssAddress, 0, sizeof(ssAddress));

    ssAddress.sin_family = AF_INET;
    ssAddress.sin_port = htons(ns->nmssp);
    ssAddress.sin_addr.s_addr = inet_addr(ns->ssip);

    if (bind(ssocket, (struct sockaddr *)&ssAddress, sizeof(ssAddress)) < 0)
    {
        perror("Error binding Naming Server socket");
        close(ssocket);
        exit(EXIT_FAILURE);
    }

    if (listen(ssocket, SOMAXCONN) < 0)
    {
        perror("Error listening on Naming Server socket");
        close(ssocket);
        exit(EXIT_FAILURE);
    }

    printf("Storage Server initialized and listening on port %d\n", ns->nmssp);

    while (1)
    {
        nmsocket = accept(ssocket, NULL, NULL);
        if (nmsocket < 0)
        {
            perror("Error in accepting client sockets");
            close(ssocket);
            exit(EXIT_FAILURE);
        }

        // bzero(commfromnm, sizeof(commfromnm));
        if (recv(nmsocket, commfromnm, sizeof(commfromnm), 0) < 0)
        {
            perror("Error in receiving data from client");
            exit(EXIT_FAILURE);
        }

        printf("From Naming server - %s\n", commfromnm);

        char *token = strtok(commfromnm, " ");
        if (strcmp(token, "CREATE") == 0)
        {
            strcpy(ac.command, "CREATE");
            token = strtok(NULL, " ");
            strcpy(ac.filepath, token);
            char abspath[4096];
            getcwd(abspath, sizeof(abspath));
            strcat(abspath, token);
            printf("Creating File/Folder......\n");
            int cre;
            cre = createFileFolder(abspath);
            if (cre == 1)
            {
                ac.success = 1;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
            else if (cre == 0)
            {
                ac.success = 0;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
        }
        else if (strcmp(token, "DELETE") == 0)
        {
            strcpy(ac.command, "DELETE");
            token = strtok(NULL, " ");
            strcpy(ac.filepath, token);
            char abspath[4096];
            getcwd(abspath, sizeof(abspath));
            strcat(abspath, token);
            printf("Deleting File/Folder......\n");
            int del;
            del = deleteFileFolder(abspath);
            if (del == 1)
            {
                ac.success = 1;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
            else if (del == 0)
            {
                ac.success = 0;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
        }
        else if(strcmp(token,"COPY")==0){
            struct Acknowledgment ac;
            char source[1024];
            char dest[1024];
            char var[1024];
            strcpy(ac.command, "COPY");
            token = strtok(NULL, " ");
            char abspath[4096];
            char copy1[4096];
           // getcwd(abspath, sizeof(abspath));
           // strcat(abspath, token);
           // strcpy(copy1,abspath);
           // strcat(copy1,"/");
            strcpy(copy1,token);
            strcpy(source, copy1);
            printf("Source is %s\n",source);
            token = strtok(NULL, " ");
            char abspath1[4096];
            char copy2[4096];
            getcwd(abspath1, sizeof(abspath1));
           // strcat(abspath1, token);
           strcpy(copy2,abspath1);
          // strcat(copy2,"/");
          strcat(copy2,token);
            strcpy(dest,copy2);
            printf("Dest is %s\n",dest);
            strcpy(var,source);
            strcat(var," ");
            strcat(var,dest);
            printf("%s\n",var);
            strcpy(ac.filepath,var);
            int copyStatus = copyFileOrDirectory(source, dest);
            if(copyStatus==1){
                ac.success=1;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                } 
            }
            else if(copyStatus == 0){
                ac.success=0;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }

            }
        }
        else if (strcmp(token, "READ") == 0)
        {
            strcpy(ac.command, "READ");
            token = strtok(NULL, " ");
            char abspath[4096];
            getcwd(abspath, sizeof(abspath));
            strcat(abspath, token);
            strcpy(ac.filepath, abspath);
            printf("Reading File ....%s\n", abspath);
            int read;
            read = readFile(abspath);
            if (read == 1)
            {
                ac.success = 1;
            }
            else if (read == 0)
            {
                ac.success = 0;
            }
        }
        else if (strcmp(token, "WRITE") == 0)
        {
            strcpy(ac.command, "WRITE");
            char filepath[1024];
            char data[100000];
            token = strtok(NULL, " ");
            strcpy(ac.filepath, token);
            char abspath[4096];
            getcwd(abspath, sizeof(abspath));
            strcat(abspath, token);
            strcpy(filepath, abspath);
            printf("Writing to File ......%s\n", filepath);
            token = strtok(NULL, " ");
            int write;
            while (token != NULL)
            {
                strcpy(data, token);
                token = strtok(NULL, " ");
                if (token != NULL)
                {
                    strcat(data, " ");
                }
                write = writeToFile(filepath, data);
            }
            if (write == 1)
            {
                ac.success = 1;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
            else if (write == 0)
            {
                ac.success = 0;
                if (send(nmsocket, &ac, sizeof(ac), 0) < 0)
                {
                    perror("Error in sending data to NS");
                    exit(EXIT_FAILURE);
                }
            }
        }
        else if (strcmp(token, "GETINFO") == 0)
        {
            strcpy(ac.command, "GETINFO");
            token = strtok(NULL, " ");
            char abspath[4096];
            getcwd(abspath, sizeof(abspath));
            strcat(abspath, token);
            strcpy(ac.filepath, abspath);
            printf("Getting information for file: %s\n", abspath);
            int get;
            get = getInfo(abspath);
            if (get == 1)
            {
                ac.success = 1;
            }
            else if (get == 0)
            {
                ac.success = 0;
            }
        }
    }

    close(ssocket);
    close(nmsocket);

    return NULL;
}

void initializeStorageServer(int clientPort)
{
    struct StorageServer ss;

    char accessiblePaths[1024];
    int nmssport;

    getcwd(ss.thispath, sizeof(ss.thispath));


    // bzero(ss.ip, sizeof(ss.ip));
    printf("Enter the IP address of the Storage Server: ");
    scanf("%s", ss.ip);

    printf("Enter a port for communication with Naming Server: ");
    scanf("%d", &nmssport);

    ss.nmPort = nmssport;
    ss.clientPort = clientPort;

    // char path[1024];
    // bzero(path, sizeof(path));
    // getcwd(path, sizeof(path));
    // strcpy(ss.thispath, path);

    // bzero(accessiblePaths, sizeof(accessiblePaths));
    printf("Enter the list of accessible paths:");
    scanf("%s", accessiblePaths);
    strcpy(ss.accessiblePaths, accessiblePaths);

    int storageServerSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (storageServerSocket < 0)
    {
        perror("Error creating Storage Server TCP socket");
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in namingServerAddress;
    memset(&namingServerAddress, 0, sizeof(namingServerAddress));

    namingServerAddress.sin_family = AF_INET;
    namingServerAddress.sin_port = htons(namingServerPort);
    namingServerAddress.sin_addr.s_addr = inet_addr(namingServerIP);

    if (connect(storageServerSocket, (struct sockaddr *)&namingServerAddress, sizeof(namingServerAddress)) < 0)
    {
        perror("Error connecting to Naming Server");
        close(storageServerSocket);
        exit(EXIT_FAILURE);
    }

    if (send(storageServerSocket, &ss, sizeof(ss), 0) < 0)
    {
        perror("Error sending data to server");
        exit(EXIT_FAILURE);
    }

    struct nmssdata nm;
    nm.nmssp = nmssport;
    strcpy(nm.ssip, ss.ip);

    if (pthread_create(&receiveThread, NULL, receiveCommand, (void *)&nm) != 0)
    {
        perror("Error creating receive thread");
        exit(EXIT_FAILURE);
    }

    struct ssclientdata c;
    c.ssclientp = ss.clientPort;
    strcpy(c.ssip, ss.ip);
    if (pthread_create(&connectionThread, NULL, cconnectionHandler, (void *)&c) != 0)
    {
        perror("Error creating receive thread");
        exit(EXIT_FAILURE);
    }
}

int main()
{
    int clientPort;
    printf("Enter the client port for Storage Server : ");
    scanf("%d", &clientPort);

    initializeStorageServer(clientPort);

    pthread_join(connectionThread, NULL);
    pthread_join(receiveThread, NULL);

    return 0;
}