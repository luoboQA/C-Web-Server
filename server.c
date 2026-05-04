#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <time.h>
#include <sys/file.h>
#include <fcntl.h>
#include "net.h"
#include "file.h"
#include "mime.h"
#include "cache.h"

#define PORT "3490"  // the port users will be connecting to

#define SERVER_FILES "./serverfiles"
#define SERVER_ROOT "./serverroot"

/**
 * Send an HTTP response
 *
 * header:       "HTTP/1.1 404 NOT FOUND" or "HTTP/1.1 200 OK", etc.
 * content_type: "text/plain", etc.
 * body:         the data to send.
 * 
 * Return the value from the send() function.
 */
int send_response(int fd, char *header, char *content_type, void *body, int content_length)
{
    const int max_response_size = 262144;
    char response[max_response_size];
    
    // Build HTTP response header
    int header_length = snprintf(response, max_response_size, 
        "%s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "\r\n",
        header, content_type, content_length);
    
    // Check if we have enough space for body
    if (header_length + content_length >= max_response_size) {
        fprintf(stderr, "Response too large\n");
        return -1;
    }
    
    // Copy body to response
    if (body != NULL && content_length > 0) {
        memcpy(response + header_length, body, content_length);
    }
    
    int response_length = header_length + content_length;
    
    // Send it all!
    int rv = send(fd, response, response_length, 0);
    
    if (rv < 0) {
        perror("send");
    }
    
    return rv;
}

/**
 * Send a /d20 endpoint response
 */
void get_d20(int fd)
{
    // Generate a random number between 1 and 20 inclusive
    srand(time(NULL));
    int random_num = (rand() % 20) + 1;
    
    // Convert to string
    char response_body[4];
    snprintf(response_body, sizeof(response_body), "%d", random_num);
    
    // Send response
    send_response(fd, "HTTP/1.1 200 OK", "text/plain", response_body, strlen(response_body));
}

/**
 * Send a 404 response
 */
void resp_404(int fd)
{
    char filepath[4096];
    struct file_data *filedata; 
    char *mime_type;
    
    // Fetch the 404.html file
    snprintf(filepath, sizeof filepath, "%s/404.html", SERVER_FILES);
    filedata = file_load(filepath);
    
    if (filedata == NULL) {
        // Send simple 404 message
        char *msg = "404 Not Found";
        send_response(fd, "HTTP/1.1 404 NOT FOUND", "text/plain", msg, strlen(msg));
        return;
    }
    
    mime_type = mime_type_get(filepath);
    send_response(fd, "HTTP/1.1 404 NOT FOUND", mime_type, filedata->data, filedata->size);
    
    file_free(filedata);
}

/**
 * Read and return a file from disk or cache
 */
void get_file(int fd, struct cache *cache, char *request_path)
{
    char filepath[4096];
    struct cache_entry *cached_entry;
    struct file_data *filedata;
    char *mime_type;
    
    // Build the full file path
    if (strcmp(request_path, "/") == 0) {
        snprintf(filepath, sizeof(filepath), "%s/index.html", SERVER_ROOT);
    } else {
        snprintf(filepath, sizeof(filepath), "%s%s", SERVER_ROOT, request_path);
    }
    
    // Check cache first
    cached_entry = cache_get(cache, request_path);
    
    if (cached_entry != NULL) {
        // Cache hit - serve from cache
        send_response(fd, "HTTP/1.1 200 OK", 
                     cached_entry->content_type, 
                     cached_entry->content, 
                     cached_entry->content_length);
        return;
    }
    
    // Cache miss - load from disk
    filedata = file_load(filepath);
    
    if (filedata == NULL) {
        // File not found
        resp_404(fd);
        return;
    }
    
    // Get MIME type
    mime_type = mime_type_get(filepath);
    
    // Store in cache for future requests
    cache_put(cache, request_path, mime_type, filedata->data, filedata->size);
    
    // Send response
    send_response(fd, "HTTP/1.1 200 OK", mime_type, filedata->data, filedata->size);
    
    file_free(filedata);
}

/**
 * Search for the end of the HTTP header
 * 
 * "Newlines" in HTTP can be \r\n (carriage return followed by newline) or \n
 * (newline) or \r (carriage return).
 */
char *find_start_of_body(char *header)
{
    // Look for double CRLF
    char *body_start = strstr(header, "\r\n\r\n");
    if (body_start != NULL) {
        return body_start + 4;
    }
    
    // Look for double LF
    body_start = strstr(header, "\n\n");
    if (body_start != NULL) {
        return body_start + 2;
    }
    
    return NULL;
}

/**
 * Handle HTTP request and send response
 */
void handle_http_request(int fd, struct cache *cache)
{
    const int request_buffer_size = 65536; // 64K
    char request[request_buffer_size];
    char method[16], path[1024], version[16];
    
    // Read request
    int bytes_recvd = recv(fd, request, request_buffer_size - 1, 0);
    
    if (bytes_recvd < 0) {
        perror("recv");
        return;
    }
    
    request[bytes_recvd] = '\0';
    
    // Parse the first line of the HTTP request
    if (sscanf(request, "%15s %1023s %15s", method, path, version) != 3) {
        // Invalid request
        resp_404(fd);
        return;
    }
    
    // Handle GET requests
    if (strcmp(method, "GET") == 0) {
        // Check for special endpoint /d20
        if (strcmp(path, "/d20") == 0) {
            get_d20(fd);
        } else {
            // Serve file
            get_file(fd, cache, path);
        }
    }
    // Handle POST requests (stretch goal)
    else if (strcmp(method, "POST") == 0) {
        // Find the start of the body
        char *body = find_start_of_body(request);
        
        if (body != NULL && strcmp(path, "/save") == 0) {
            // Save posted data
            send_response(fd, "HTTP/1.1 200 OK", "text/plain", "Data received", 13);
        } else {
            resp_404(fd);
        }
    }
    else {
        // Method not supported
        send_response(fd, "HTTP/1.1 501 NOT IMPLEMENTED", "text/plain", 
                     "Method not implemented", 21);
    }
}

/**
 * Main
 */
int main(void)
{
    int newfd;  // listen on sock_fd, new connection on newfd
    struct sockaddr_storage their_addr; // connector's address information
    char s[INET6_ADDRSTRLEN];
    
    struct cache *cache = cache_create(10, 0);
    
    // Get a listening socket
    int listenfd = get_listener_socket(PORT);
    
    if (listenfd < 0) {
        fprintf(stderr, "webserver: fatal error getting listening socket\n");
        exit(1);
    }
    
    printf("webserver: waiting for connections on port %s...\n", PORT);
    
    // This is the main loop that accepts incoming connections and
    // responds to the request. The main parent process
    // then goes back to waiting for new connections.
    
    while(1) {
        socklen_t sin_size = sizeof their_addr;
        
        // Parent process will block on the accept() call until someone
        // makes a new connection:
        newfd = accept(listenfd, (struct sockaddr *)&their_addr, &sin_size);
        if (newfd == -1) {
            perror("accept");
            continue;
        }
        
        // Print out a message that we got the connection
        inet_ntop(their_addr.ss_family,
            get_in_addr((struct sockaddr *)&their_addr),
            s, sizeof s);
        printf("server: got connection from %s\n", s);
        
        // newfd is a new socket descriptor for the new connection.
        // listenfd is still listening for new connections.
        
        handle_http_request(newfd, cache);
        
        close(newfd);
    }
    
    // Unreachable code
    cache_free(cache);
    return 0;
}
