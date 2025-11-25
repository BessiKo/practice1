#include "process.h"
#include <cstring>
#include <getopt.h>
#include <iostream>
#include <netdb.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

void handleClient(int clientFd) {
    char buf[8192];
    ssize_t n = recv(clientFd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
        close(clientFd);
        return;
    }
    buf[n] = '\0';

    string response = processQuery(string(buf));
    send(clientFd, response.c_str(), response.size(), 0);
    close(clientFd);
}

int startServer() {
    int serverFd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd == -1) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(7432);

    if (bind(serverFd, (struct sockaddr*)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(serverFd);
        return 1;
    }

    if (listen(serverFd, 10) == -1) {
        perror("listen");
        close(serverFd);
        return 1;
    }

    cout << "Listen\n";

    while (true) {
        int clientFd = accept(serverFd, nullptr, nullptr);
        if (clientFd == -1)
            continue;
        thread(handleClient, clientFd).detach();
    }

    close(serverFd);
    return 0;
}

int startClient(const string& host, const string& schema, const string& query) {
    string command = "-s \"" + schema + "\" -q \"" + query + "\"";

    struct addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* result = nullptr;
    int status = getaddrinfo(host.c_str(), "7432", &hints, &result);
    if (status != 0) {
        cerr << "Error: cannot resolve host '" << host << "': " << gai_strerror(status) << "\n";
        return 1;
    }

    int sockfd = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (sockfd == -1) {
        perror("socket");
        freeaddrinfo(result);
        return 1;
    }

    if (connect(sockfd, result->ai_addr, result->ai_addrlen) != 0) {
        cerr << "Failed to connect to " << host << ":7432\n";
        close(sockfd);
        freeaddrinfo(result);
        return 1;
    }

    freeaddrinfo(result);

    command += '\n';
    send(sockfd, command.c_str(), command.size(), 0);

    char buf[4096];
    ssize_t n = recv(sockfd, buf, sizeof(buf) - 1, 0);
    if (n > 0) {
        buf[n] = '\0';
        cout << buf;
    }

    close(sockfd);
    return 0;
}

int main(int argc, char* argv[]) {
    string host;
    string schema;
    string query;
    bool serverMode = false;

    int opt;
    while ((opt = getopt(argc, argv, "c:s:q:l")) != -1) {
        switch (opt) {
        case 'c':
            host = optarg;
            break;
        case 's':
            schema = optarg;
            break;
        case 'q':
            query = optarg;
            break;
        case 'l':
            serverMode = true;
            break;
        default:
            cerr << "Usage (client): " << argv[0] << " -c <host> -s \"<schema>\" -q \"<query>\"\n";
            cerr << "Usage (server): " << argv[0] << " -l\n";
            return 1;
        }
    }

    if (serverMode) {
        return startServer();
    }

    if (host.empty() || schema.empty() || query.empty()) {
        cerr << "Error: -c, -s, and -q are required in client mode\n";
        cerr << "Usage: " << argv[0] << " -c <host> -s \"<schema>\" -q \"<query>\"\n";
        return 1;
    }

    return startClient(host, schema, query);
}