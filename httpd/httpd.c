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

#define THREAD_NUM 5
#define AcceptRequest_Len 512

typedef struct {
	int client_socket;
	int seq_id;
	int is_free;
}AcceptRequest;

typedef struct {
	int server_socket;
	struct sockaddr *client_addr;
	int client_len;
} ThreadArg_Ac_que;

typedef struct {
	int client_socket;
	int seq_id;
} ThreadArg;

static pthread_t tids[THREAD_NUM];
static AcceptRequest ac_que[AcceptRequest_Len];
static int ac_que_cnt=0;
static int th_req_cnt=0;
static int gb_sqe_id=0;

static ThreadArg thd_args[THREAD_NUM];
static cond_t cond_produce = COND_INIT();
static cond_t cond_consume = COND_INIT();
static cond_t cond_log = COND_INIT();
static mutex_t mut_t = MUTEX_INIT();
static mutex_t mut_log = MUTEX_INIT();



// Revise this.
void handle_request(ThreadArg*ta);

// Call this.
void log_request(const char *method, const char *path, int status_code);

void *accept_fun(void*arg){
	ThreadArg_Ac_que *a = (ThreadArg_Ac_que *)arg;
	int server_socket = a->server_socket;

	while (1){
		struct sockaddr_in addr;
		socklen_t len = sizeof(addr);
		int client_socket = accept(server_socket, (struct sockaddr *)&addr, &len);

		if (client_socket < 0) {
			perror("Accept failed");
			continue;  // Continue listening for other connections
		}

//		int tmp_cnt = ac_que_cnt%AcceptRequest_Len;
//		if(ac_que[tmp_cnt].is_free==0){
//			continue;
//		}

		mutex_lock(&mut_t);
		int tmp_cnt = ac_que_cnt%AcceptRequest_Len;
		while (ac_que_cnt - th_req_cnt == AcceptRequest_Len)
			cond_wait(&cond_produce, &mut_t);

		ac_que[tmp_cnt].client_socket=client_socket;
		ac_que[tmp_cnt].seq_id=ac_que_cnt+1;
		ac_que[tmp_cnt].is_free=0;
		ac_que_cnt++;
		cond_signal(&cond_consume);
		mutex_unlock(&mut_t);
	}
}

void prepare_timeinfo(int client_socket){
	struct timeval timeout;
	timeout.tv_sec = 30;  // 30 seconds timeout
	timeout.tv_usec = 0;
	setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
			   (const char*)&timeout, sizeof(timeout));
	setsockopt(client_socket, SOL_SOCKET, SO_SNDTIMEO,
			   (const char*)&timeout, sizeof(timeout));
}

void *worker(void *arg){

	ThreadArg *ta = (ThreadArg *) arg;

	while (1) {
		mutex_lock(&mut_t);

		while ( th_req_cnt ==ac_que_cnt ) {
			cond_wait(&cond_consume, &mut_t);
		}

		int tmp_cnt = th_req_cnt%AcceptRequest_Len;
		ta->client_socket = ac_que[tmp_cnt].client_socket;
		ta->seq_id = ac_que[tmp_cnt].seq_id;
		ac_que[tmp_cnt++].is_free = 1;
		th_req_cnt++;

		cond_signal(&cond_produce);
		mutex_unlock(&mut_t);

		prepare_timeinfo(ta->client_socket);

		handle_request(ta);
	}
/*
	struct timeval timeout;
	timeout.tv_sec = 30;  // 30 seconds timeout
	timeout.tv_usec = 0;
	setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO,
			   (const char*)&timeout, sizeof(timeout));
	setsockopt(client_socket, SOL_SOCKET, SO_SNDTIMEO,
			   (const char*)&timeout, sizeof(timeout));
*/
	// Process the client request
}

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


	ThreadArg_Ac_que ta_ac_que={
			.server_socket=server_socket,
			.client_addr=&client_addr,
			.client_len=&client_len
	};
	pthread_create(&tids[0],NULL, accept_fun,&ta_ac_que);


	for(int i=1;i<5;i++){
		thd_args[i].client_socket=-1;
		thd_args[i].seq_id=-1;
		pthread_create(&tids[i],NULL,worker,&thd_args[i]);
	}




    // Main server loop - alccept and process connections indefinitey
/*    while (1) {
        // Accept new client connection
	accept_fun(server_socket,&client_addr,&client_len);
        if ((client_socket = accept(server_socket,
                                    (struct sockaddr *)&client_addr,
                                    &client_len)) < 0) {
            perror("Accept failed");
            continue;  // Continue listening for other connections
        }

		//并行开始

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
*/
    // Clean up (note: this code is never reached in this example)

	for (int i = 0; i < THREAD_NUM; ++i) {
		pthread_join(tids[i],NULL);
	}

	close(server_socket);

    return 0;
}

typedef struct Environ_Variable{
	char method[16];
	char path[128];
	char query[128];
}Env_Var;

typedef struct ToCus_Info{
	int status_code;
	char* info;
	size_t info_len;
}Toc_info;

int find_sp(char * s){

	for(int i=0;i< strlen(s);i++){
		if(s[i]==' ')
			return i;
	}
	return -1;
}

void paraphrase_env(char *line,Env_Var *envVar){
	char *para_line=NULL;

	int line_len = strlen(line);

	int first_sp = find_sp(line);
	int rel_sp2 = find_sp(line + first_sp + 1);
	int second_sp = (rel_sp2 < 0) ? -1 : first_sp + 1 + rel_sp2;

	int que=-1;
	for(int i=first_sp;i<second_sp;i++){
		if(line[i]=='?')
		{
			que=i;
			break;
		}
	}

	int path_end = (que >= 0) ? que : second_sp;

	snprintf(envVar->method, sizeof(envVar->method),
			 "%.*s", first_sp, line);

	snprintf(envVar->path, sizeof(envVar->path),
			 "%.*s", path_end - (first_sp + 1),
			 line + first_sp + 1);

	snprintf(envVar->query, sizeof(envVar->query),
			 "%.*s", (que >= 0) ? second_sp - (que + 1) : 0,
			 (que >= 0) ? line + que + 1 : "");

	return ;

	/*
	char &REQUEST_METHOD=envVar->method;
	char &REQUEST_PATH=envVar->path;
	char &QUERY_STRING=envVar->query;

	snprintf(REQUEST_METHOD,sizeof (REQUEST_METHOD),"%.*s",first_sp-1,line);
	snprintf(REQUEST_PATH,sizeof (REQUEST_PATH),"%.*s",que-first_sp,(char *)line+first_sp+1);
	snprintf(QUERY_STRING,sizeof (QUERY_STRING),"%.*s",second_sp-que,(char *)line+que+1);

	Env_Var env_v={
			.method=REQUEST_PATH,
			.path=REQUEST_PATH,
			.query=QUERY_STRING
	};

	return env_v;
	 */
}

int parse_cgi_status(const char *line){
	if(strncmp(line,"HTTP/",5)!=0){
		return 200;
	}

	const char *res = strchr(line,' ');
	if(!res){
		return 200;
	}

	return atoi(res+1);

}

int get_cgi(Env_Var*envVar,Toc_info*tocInfo){
	tocInfo->status_code=200;
	tocInfo->info=NULL;
	tocInfo->info_len=0;

	int fd[2];
	if (pipe(fd) == -1) {
		tocInfo->status_code=500;
		perror("pipe");
		return -1;
	}

	char script[256];
	snprintf(script,sizeof (script),"cgi-bin/%s",envVar->path+9);

	if(access(script,X_OK)!=0){
		close(fd[0]);
		close(fd[1]);
		tocInfo->status_code=404;
		return -1;
	}

	pid_t pid = fork();
	if(pid<0){
		close(fd[0]);
		close(fd[1]);

		tocInfo->status_code=500;
		return -1;
	}
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1],STDOUT_FILENO );
		close(fd[1]);

		char *argv[] = { envVar->path, NULL };

		setenv("REQUEST_METHOD", envVar->method, 1);
		setenv("QUERY_STRING", envVar->query, 1);

		if(execl(script,script, NULL)!=0){
			tocInfo->status_code=500;
			perror("execl");
			_exit(1);
		};
		_exit(1);
	}

	close(fd[1]);

	size_t buf_len=1024*1024;
	char *buf= malloc(buf_len + 1);

	if (!buf) {
		close(fd[0]);
		waitpid(pid, NULL, 0);
		tocInfo->status_code = 500;
		return -1;
	}

	size_t len=0;
	ssize_t n;
	while ((n=read(fd[0],buf+len,buf_len-len))>0) {
		len+=(size_t)n;

		if(len==buf_len){
			tocInfo->status_code=500;
			tocInfo->info=NULL;
			tocInfo->info_len=0;
			close(fd[0]	);
			waitpid(pid,NULL,0);
			free(buf);
			return -1;
		}
	}
	close(fd[0]);
	buf[len]='\0';

	tocInfo->info = buf;
	tocInfo->info_len = len;


//	int flag=1;

//	while (getline(&line, &cap, fp) != -1) {
//		if(flag){
//			tocInfo->status_code = parse_cgi_status(line);
//			flag=0;
//		}
//	}

	char *nl = strpbrk(buf, "\r\n");
	size_t first_len = nl ? (size_t)(nl - buf) : len;

	char first_line[128];
	snprintf(first_line, sizeof(first_line), "%.*s",
			 (int)first_len, buf);

	tocInfo->status_code = parse_cgi_status(first_line);


	int status;
	waitpid(pid, &status, 0);

	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		tocInfo->status_code = 500;
		tocInfo->info = NULL;
		tocInfo->info_len = 0;
		free(buf);
		return -1;
	}

//	free(buf);
	return  0;

}

/*
int get_cgi(Env_Var*envVar,int client_socket,Toc_info* tocInfo){

	int status_code=200;

	int fd[2];
	if (pipe(fd) == -1) {
		status_code=500;
		perror("pipe");
		return status_code;
	}

	char script[256];
	snprintf(script,sizeof (script),"cgi-bin/%s",envVar->path+9);

	if(access(script,X_OK)!=0){
		status_code=404;
		return status_code;
	}

	pid_t pid = fork();
	if(pid<0){
		status_code=500;
		return status_code;
	}
	if (pid == 0) {
		close(fd[0]);
		dup2(fd[1],STDOUT_FILENO );
		close(fd[1]);


//		char env_path[256];
//		sprintf(env_path,"\"%.*s\"",envVar->path)
		char *argv[] = { envVar->path, NULL };

		setenv("REQUEST_METHOD", envVar->method, 1);
		setenv("QUERY_STRING", envVar->query, 1);

		if(execl(script,argv, NULL)!=0){
			status_code=500;
			perror("execl");
			_exit(1);
		};
//		execve(envVar->path,argv, environ);
		_exit(1);
	}

	close(fd[1]);
	FILE *fp = fdopen(fd[0], "r");
	if(fp==NULL){
		status_code=500;
		return status_code;
	}

	char *line = NULL;
	size_t cap = 0;
	int flag=1;

	while (getline(&line, &cap, fp) != -1) {
		if(flag){
			status_code = parse_cgi_status(line);
			flag=0;
		}
		send(client_socket,line, strlen(line),0);
	}

	int status;
//		free(std_out);
	waitpid(pid, &status, 0);


	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		status_code = 500;
		free(line);
		fclose(fp);
		return status_code;
	}

	free(line);
	fclose(fp);
	return  status_code;
}*/



static int send_all(int client_socket,const char *buf,size_t len){
	size_t	offset = 0;
//	size_t len=tocInfo->info_len;
	while (offset<len){
		ssize_t n =send(client_socket,buf + offset,len-offset,0);
		if(n<=0) return -1;
		offset+=(size_t)n;
	}

	return 0;
}

static int send_message(int client_socket,Toc_info*tocInfo){
	if(tocInfo->info==NULL &&tocInfo->info_len>0){
		return -1;
	}

	return send_all(client_socket,tocInfo->info,tocInfo->info_len);
}


const char* error_message(int status_code){
	//200 / 404 / 500
	switch (status_code) {
		case 200:
			return "OK";
		case 400:
			return "Bad Request";
		case 403:
			return "Forbidden";
		case 404:
			return "Not Found";
		case 405:
			return "Method Not Allowed";
		case 500:
			return "Internal Server Error";
		default:
			return "Error";
	}
}



static int send_error(int client_socket,Toc_info *tocInfo){
	//200 / 404 / 500
	int code = tocInfo->status_code;
	const char *reason = error_message(code);
	char body[128];
	int body_n= snprintf(body,sizeof (body),"%d %s\n",tocInfo->status_code,reason);
	if(body_n<0 || body_n>=(int )sizeof (body))
		return -1;

	char header[1024];
	int header_n = snprintf(header,sizeof (header),"HTTP/1.1 %d %s\r\n"
													"Content-Type:text/plain; charset=UTF-8\r\n"
													"Content-Length: %d\r\n"
													"Connection: close\r\n"
													"\r\n",
													code,reason, body_n);

//	if(send_message(client_socket,header,(size_t)header_n)<0))
//		return -1;
//
//	if(send_message(client_socket,body,(size_t)body_n)<0)
//		return -1;

	if(header_n<0 ||header_n>=(int )sizeof (header)){
		return -1;
	}

	if(send_all(client_socket,header,(size_t)header_n)<0){
		return -1;
	}

	return send_all(client_socket,body,(size_t)body_n);
}

void handle_request(ThreadArg*ta) {
	int client_socket = ta->client_socket;
    char buffer[BUFFER_SIZE];
    int bytes_received;

	// Read request
    bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received <= 0) {
        return;
    }
    buffer[bytes_received] = '\0';

//    printf("Got a new request:\n%s\n", buffer);

    // Send "Under construction" response
    const char *response_body = "Under construction";
    int body_length = strlen(response_body);

    char content_length_header[64];
    sprintf(content_length_header, "Content-Length: %d\r\n", body_length);

	Env_Var env_base;
	Env_Var *env_v =&env_base;
	paraphrase_env(buffer,env_v);

	Toc_info tocInfo = {
			.status_code =500, .info=NULL,.info_len = 0
	};

	if (strncmp(env_v->path, "/cgi-bin/", 9) == 0)	{
		int flag =  get_cgi(env_v,&tocInfo);
		if(flag==0){
			send_message(client_socket,&tocInfo);
		}else{
			send_error(client_socket,&tocInfo);
		}
	}else{
		tocInfo.status_code=200;
		send(client_socket, "HTTP/1.1 200 OK\r\n", 17, 0);
		send(client_socket, "Content-Type: text/plain\r\n", 26, 0);
		send(client_socket, content_length_header, strlen(content_length_header), 0);
		send(client_socket, "Connection: close\r\n", 19, 0);
		send(client_socket, "\r\n", 2, 0);
		send(client_socket, response_body, body_length, 0);
	}

	mutex_lock(&mut_log);
	while (ta->seq_id !=gb_sqe_id+1){
		cond_wait(&cond_log,&mut_log);
	}
	log_request(env_v->method,env_v->path,tocInfo.status_code);
	gb_sqe_id++;
	cond_broadcast(&cond_log);
	mutex_unlock(&mut_log);

	free(tocInfo.info);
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
