#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int serve(int listener) {
  int fd = accept(listener, NULL, NULL);
  if (fd == -1) return 1;
  char buf[8192] = {0};
  size_t n = 0;
  char *body;
  do {
    ssize_t got = read(fd, buf+n, sizeof buf-n-1);
    if (got <= 0) return 1;
    n += got;
    body = strstr(buf, "\r\n\r\n");
  } while (!body || (!strncmp(buf,"POST ",5) && strlen(body+4) < 4));
  int missing = !strncmp(buf,"GET /missing ",13);
  const char *response = !strncmp(buf,"POST ",5) ? body+4 : "ok";
  int rc = dprintf(fd,"HTTP/1.1 %s\r\nConnection: close\r\nContent-Length: %zu\r\n\r\n%s",
                   missing ? "404 Not Found" : "200 OK",strlen(response),response);
  close(fd);
  return rc < 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1],"wait")) { sleep(3); return 1; }
  if (argc == 3 && !strcmp(argv[1],"echo")) {
    puts(argv[2]);
    fputs("stderr",stderr);
    return 7;
  }
  alarm(30);
  int listener = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in addr = {.sin_family=AF_INET, .sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
  socklen_t len = sizeof addr;
  if (listener < 0 || bind(listener,(struct sockaddr*)&addr,len) ||
      getsockname(listener,(struct sockaddr*)&addr,&len) || listen(listener,4)) {
    perror("loopback");
    return 1;
  }
  char url[80];
  snprintf(url,sizeof url,"http://127.0.0.1:%u",ntohs(addr.sin_port));
  char folder[] = "build-extras/test-XXXXXX";
  if (!mkdtemp(folder)) return 1;
  pid_t server = fork();
  if (server < 0) return 1;
  if (!server) {
    alarm(25);
    for (int i = 0; i < 3; i++) if (serve(listener)) _exit(1);
    _exit(0);
  }
  close(listener);
  pid_t child = fork();
  if (child == 0) {
    setenv("no_proxy","127.0.0.1",1);
    execl("./arc","./arc","tests/extras/services.arc","--",argv[0],folder,url,(char*)NULL);
    _exit(127);
  }
  int status = 0, result = 0;
  int ok = child > 0 && waitpid(child,&status,0) == child && WIFEXITED(status) &&
           WEXITSTATUS(status) == 0;
  if (!ok) kill(server,SIGTERM);
  ok = waitpid(server,&result,0) == server && WIFEXITED(result) && WEXITSTATUS(result)==0 && ok;
  char path[128];
  snprintf(path,sizeof path,"%s/data/hello.gz",folder);
  unlink(path);
  snprintf(path,sizeof path,"%s/data/test.zip",folder);
  unlink(path);
  snprintf(path,sizeof path,"%s/data",folder);
  rmdir(path);
  rmdir(folder);
  return ok ? 0 : 1;
}
