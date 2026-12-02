#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <time.h>
#include <errno.h>
#include <signal.h>

// Don't include these in another file.
#include "thread.h"
#include "thread-sync.h"

#define BUFFER_SIZE 4096
#define MAX_PATH_LENGTH 1024
#define DEFAULT_PORT 8080

// Revise this.
void handle_request(int client_socket);

// Call this.
void log_request(const char *method, const char *path, int status_code);

int main(int argc, char *argv[]) {
    // Socket variables
    int server_socket, client_socket;
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);

    // Get port from command line or use default
    int port = (argc > 1) ? atoi(argv[1]) : DEFAULT_PORT;

    // Set up signal handler for SIGPIPE to prevent crashes
    // when client disconnects
    signal(SIGPIPE, SIG_IGN);

    // Create socket
    if ((server_socket = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Socket creation failed");
        exit(EXIT_FAILURE);
    }

    // Set socket options to reuse address
    // (prevents "Address already in use" errors)
    int opt = 1;
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("Setsockopt failed");
        exit(EXIT_FAILURE);
    }

    // Configure server address
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;         // IPv4
    server_addr.sin_addr.s_addr = INADDR_ANY; // Accept connections on any interface
    server_addr.sin_port = htons(port);       // Convert port to network byte order

    // Bind socket to address and port
    if (bind(server_socket, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("Bind failed");
        exit(EXIT_FAILURE);
    }

    // Listen for incoming connections with system-defined maximum backlog
    if (listen(server_socket, SOMAXCONN) < 0) {
        perror("Listen failed");
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d...\n", port);

    // Main server loop - alccept and process connections indefinitey
    while (1) {
        // Accept new client connection
        if ((client_socket = accept(server_socket,
                                    (struct sockaddr *)&client_addr,
                                    &client_len)) < 0) {
            perror("Accept failed");
            continue;  // Continue listening for other connections
        }

        // Set timeouts to prevent hanging on slow or dead connections
        struct timeval timeout;
        timeout.tv_sec = 30;  // 30 seconds timeout
        timeout.tv_usec = 0;
        setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
                   (const char*)&timeout, sizeof(timeout));
        setsockopt(client_socket, SOL_SOCKET, SO_SNDTIMEO,
                   (const char*)&timeout, sizeof(timeout));

        // Process the client request
        handle_request(client_socket);
    }

    // Clean up (note: this code is never reached in this example)
    close(server_socket);
    return 0;
}

typedef struct Environ_Variable{
	char method[16];
	char path[128];
	char query[128];
}Env_Var;

int find_sp(char * s){

	for(int i=0;i< strlen(s);i++){
		if(s[i]==' ')
			return i;
	}
	return -1;
}

Env_Var *paraphrase_content(char *line){
	char *para_line=NULL;

	int line_len = strlen(line);

	int first_sp = find_sp(line);
	int rel_sp2 = find_sp(line + first_sp + 1);
	int second_sp = (rel_sp2 < 0) ? -1 : first_sp + 1 + rel_sp2;

	int que=0;
	for(int i=first_sp;i<second_sp;i++){
		if(line[i]=='?')
		{
			que=i;
			break;
		}
	}

	char REQUEST_METHOD[16];
	char REQUEST_PATH[128];
	char QUERY_STRING[128];

	snprintf(REQUEST_METHOD,sizeof (REQUEST_METHOD),"%.*s",first_sp-1,line);
	snprintf(REQUEST_PATH,sizeof (REQUEST_PATH),"%.*s",que-first_sp,(char *)line+first_sp+1);
	snprintf(QUERY_STRING,sizeof (QUERY_STRING),"%.*s",second_sp-que,(char *)line+que+1);

	Env_Var env_v={
			.method=REQUEST_PATH,
			.path=REQUEST_PATH,
			.query=QUERY_STRING
	};

	return env_v;
}

char *get_cgi(Env_Var*envVar,int client_socket){
	char *std_out[256]={0};



	int fd[2];
	if (pipe(fd) == -1) {
		perror("pipe");
		return NULL;
	}

	pid_t pid = fork();
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1],STDOUT_FILENO );
		close(fd[1]);


//		char env_path[256];
//		sprintf(env_path,"\"%.*s\"",envVar->path)
		char *argv[] = { envVar->path, NULL };

		setenv("REQUEST_METHOD", method, 1);
		setenv("QUERY_STRING", query, 1);

		execl("cgi-bin/echo", "cgi-bin/echo", NULL);

		execve(envVar->path,argv, environ);
		perror("exec");
		_exit(1);
	}else{
		close(fd[1]);
		FILE *fp = fdopen(fd[0], "r");
		char *line = NULL;
		size_t cap = 0;

		while (getline(&line, &cap, fp) != -1) {
			char name[64];
		}

//		free(std_out);
		fclose(fp);
		waitpid(pid, &tmp_stat, 0);
	}

	return NULL;
}

void handle_request(int client_socket) {
    char buffer[BUFFER_SIZE];
    int bytes_received;

    // Read request
    bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received <= 0) {
        return;
    }
    buffer[bytes_received] = '\0';

    printf("Got a new request:\n%s\n", buffer);

    // Send "Under construction" response
    const char *response_body = "Under construction";
    int body_length = strlen(response_body);

    char content_length_header[64];
    sprintf(content_length_header, "Content-Length: %d\r\n", body_length);

	Env_Var *env_v =  paraphrase_content(buffer);
	if (strncmp(env_v->path, "/cgi-bin/", 9) == 0)	{
		char*res =  get_cgi(env_v,client_socket);
	}else{
		return NULL;
	}



    send(client_socket, "HTTP/1.1 200 OK\r\n", 17, 0);
    send(client_socket, "Content-Type: text/plain\r\n", 26, 0);
    send(client_socket, content_length_header, strlen(content_length_header), 0);
    send(client_socket, "Connection: close\r\n", 19, 0);
    send(client_socket, "\r\n", 2, 0);
    send(client_socket, response_body, body_length, 0);

    // Close the connection
    close(client_socket);
}

void log_request(const char *method, const char *path, int status_code) {
    time_t now;
    struct tm *tm_info;
    char timestamp[26];

    time(&now);
    tm_info = localtime(&now);
    strftime(timestamp, 26, "%Y-%m-%d %H:%M:%S", tm_info);

    // In real systems, we write to a log file,
    // like /var/log/nginx/access.log
    printf("[%s] [%s] [%s] [%d]\n", timestamp, method, path, status_code);
    fflush(stdout);
}
