// HTTPD 并发计时插桩版（备份用，不参与 make all）
// 放置位置：httpd/bench/ 下，避免被 .shadow/oslab.mk 的
//   SRCS := $(shell find . -maxdepth 1 -name "*.c")
// 扫到，否则会和 httpd.c 的 main 重复定义。
//
// 与 httpd.c 的差异：
//   1. WORKERS 可配置（默认 4），便于编 1 worker 对照版；
//   2. handle_request 的 CGI 分支外层加了 stat_begin/stat_end；
//   3. 顺手修了几处编译/运行问题（原型、mutex_unlock、越界写、close 位置）。
//
// 统计输出到 stderr，格式：
//   [cgi] seq=.. dur=.. active=.. max=.. n=.. total=.. wall=.. par=..

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/time.h>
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

// 可配置 worker 数；-DWORKERS=1 编串行对照版
#ifndef WORKERS
#define WORKERS 4
#endif
#define THREAD_NUM (WORKERS + 1)   // 1 个 accept + WORKERS 个 worker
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

// ---------------- CGI 并发统计（插桩） ----------------
static mutex_t mut_stat = MUTEX_INIT();
static int    stat_active = 0;      // 当前正在跑的 CGI 数
static int    stat_max = 0;         // 历史峰值
static long   stat_done = 0;        // 已完成的 CGI 请求数
static double stat_total = 0.0;     // 累计 CGI 服务时间
static double stat_first = 0.0;     // 第一个 CGI 开始时间
static double stat_last = 0.0;      // 最近一个 CGI 结束时间
static int    stat_started = 0;

static double stat_now(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void stat_begin(void) {
	double t = stat_now();
	mutex_lock(&mut_stat);
	stat_active++;
	if (stat_active > stat_max) stat_max = stat_active;
	if (!stat_started) { stat_first = t; stat_started = 1; }
	mutex_unlock(&mut_stat);
}

static void stat_end(int seq, double dur) {
	double t = stat_now();
	mutex_lock(&mut_stat);
	stat_active--;
	stat_done++;
	stat_total += dur;
	stat_last = t;
	double wall = stat_last - stat_first;
	double par = wall > 0 ? stat_total / wall : 0.0;
	fprintf(stderr,
		"[cgi] seq=%d dur=%.3f active=%d max=%d n=%ld total=%.2f wall=%.2f par=%.2f\n",
		seq, dur, stat_active, stat_max, stat_done,
		stat_total, wall, par);
	mutex_unlock(&mut_stat);
}
// ------------------------------------------------------

// Revise this.
void handle_request(ThreadArg *ta);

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

		mutex_lock(&mut_t);

		while (ac_que_cnt - th_req_cnt == AcceptRequest_Len)
			cond_wait(&cond_produce, &mut_t);

		int tmp_cnt = ac_que_cnt % AcceptRequest_Len;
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
		ac_que[tmp_cnt].is_free = 1;
		th_req_cnt++;

		cond_signal(&cond_produce);
		mutex_unlock(&mut_t);

		prepare_timeinfo(ta->client_socket);

		handle_request(ta);
	}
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

	for(int i=1;i<=WORKERS;i++){
		thd_args[i].client_socket=-1;
		thd_args[i].seq_id=-1;
		pthread_create(&tids[i],NULL,worker,&thd_args[i]);
	}

	// 注意：这里不能先 close(server_socket)，否则 accept 线程会 EBADF
	for (int i = 0; i < THREAD_NUM; ++i) {
		pthread_join(tids[i],NULL);
	}

    // Clean up (never reached)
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

	return  0;

}

static int send_all(int client_socket,const char *buf,size_t len){
	size_t	offset = 0;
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
		// ---------------- 插桩：包住 CGI 执行 ----------------
		stat_begin();
		double stat_t0 = stat_now();
		int flag =  get_cgi(env_v,&tocInfo);
		stat_end(ta->seq_id, stat_now() - stat_t0);
		// ----------------------------------------------------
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
