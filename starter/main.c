/* Starts Ultimate IPTV on a jailbroken PS5: puts the app in /data, makes a tile on the home screen and opens the app as a
   normal full-screen app.

   This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License
   as published by the Free Software Foundation; either version 3, or (at your option) any later version. See LICENSE.
   Opening the app (hbldr, elfldr, pt, notify) and making the tile are based on ps5-payload-websrv by John Tornblom. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>
#include <ps5/kernel.h>
#include "hbldr.h"
#include "notify.h"

#define NAME "uiptv-start.elf"
#define TITLE "UIPT00001"
#define PORT 8687
#define DATA "/data/ultimateiptv"

extern const uint8_t app_elf[], app_elf_end[], icon_png[], icon_png_end[], param_json[], param_json_end[];

int sceAppInstUtilInitialize(void);
int sceAppInstUtilAppInstallAll(void*);
int sceUserServiceInitialize(void*);

uint8_t* fs_readfile(const char* path, size_t* size) {
  struct stat st;
  uint8_t* buf = 0;
  int fd = open(path, O_RDONLY);
  if(fd < 0) return 0;
  if(!fstat(fd, &st) && (buf=malloc(st.st_size + 1))) {
    size_t n = 0;
    ssize_t r;
    while(n < st.st_size && (r=read(fd, buf+n, st.st_size-n)) > 0) n += r;
    if(n != st.st_size) { free(buf); buf = 0; }
    else if(size) *size = n;
  }
  close(fd);
  return buf;
}

static int write_file(const char* path, const uint8_t* from, const uint8_t* to) {
  char tmp[256];
  int fd, ok = 1;
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  if((fd=open(tmp, O_CREAT|O_TRUNC|O_WRONLY, 0755)) < 0) { perror(tmp); return -1; }
  while(from < to) {
    ssize_t n = write(fd, from, to-from);
    if(n <= 0) { perror(path); ok = 0; break; }
    from += n;
  }
  close(fd);
  if(!ok || rename(tmp, path)) { unlink(tmp); return -1; }
  return 0;
}

static pid_t find_pid(const char* name) {
  int mib[4] = {1, 14, 8, 0};
  pid_t me = getpid(), pid = -1;
  size_t size;
  uint8_t* buf;
  if(sysctl(mib, 4, 0, &size, 0, 0) || !(buf=malloc(size))) return -1;
  if(!sysctl(mib, 4, buf, &size, 0, 0)) {
    for(uint8_t* p=buf; p<buf+size; p+=*(int*)p) {
      if(*(int*)p <= 0) break;
      if(!strcmp(name, (char*)p+447) && *(pid_t*)&p[72] != me) pid = *(pid_t*)&p[72];
    }
  }
  free(buf);
  return pid;
}

static int make_tile(void) {
  int (*install)(const char*, const char*, void*) = 0;
  struct stat st;
  uint32_t lib;
  if(!stat("/user/appmeta/" TITLE "/param.json", &st)) return 0;
  mkdir("/user/app/" TITLE, 0755);
  mkdir("/user/app/" TITLE "/sce_sys", 0755);
  if(write_file("/user/app/" TITLE "/sce_sys/param.json", param_json, param_json_end) ||
     write_file("/user/app/" TITLE "/sce_sys/icon0.png", icon_png, icon_png_end)) return -1;
  if(!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &lib)) install = (void*)kernel_dynlib_resolve(-1, lib, "Wudg3Xe3heE");
  return install ? install(TITLE, "/user/app/", 0) : sceAppInstUtilAppInstallAll(0);
}

/* ptrace needs the console in debug mode; the ELF loader normally did this already */
static int debug_mode(void) {
  uint8_t qa[16], token;
  uint32_t sec;
  if(kernel_get_secflags(&sec) || kernel_get_utokflags(&token) || kernel_get_qaflags(qa)) return -1;
  qa[1] |= 3;
  qa[2] |= 1;
  return kernel_set_utokflags(token | 1) || kernel_set_secflags(sec | 0x14) || kernel_set_qaflags(qa);
}

static int start_app(void) {
  char* argv[] = {DATA "/ultimateiptv.elf", 0};
  char* envp[] = {0};
  int out = open(DATA "/output.txt", O_CREAT|O_TRUNC|O_WRONLY, 0644);
  pid_t pid = hbldr_launch(DATA, DATA "/ultimateiptv.elf", out, argv, envp);
  if(pid < 0 && !debug_mode()) {
    puts("trying again in debug mode");
    pid = hbldr_launch(DATA, DATA "/ultimateiptv.elf", out, argv, envp);
  }
  if(out >= 0) close(out);
  printf("app: pid %d\n", pid);
  return pid < 0 ? -1 : 0;
}

static void answer(int fd, const char* type, const char* body, size_t len) {
  char head[200];
  int n = snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\nCache-Control: no-store\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", type, len);
  send(fd, head, n, MSG_NOSIGNAL);
  while(len) { ssize_t w = send(fd, body, len, MSG_NOSIGNAL); if(w <= 0) break; body += w; len -= w; }
}

static void log_files(int fd) {
  static const char* names[] = {"starter.txt", "output.txt", "log.txt"};
  char *all = calloc(1, 1), path[128];
  size_t len = 0;
  for(int i=0; i<3; i++) {
    size_t n = 0;
    uint8_t* d;
    snprintf(path, sizeof(path), DATA "/%s", names[i]);
    d = fs_readfile(path, &n);
    if(n > 200000) n = 200000;
    if((all=realloc(all, len + n + 64))) { len += sprintf(all+len, "== %s\n", names[i]); if(d) memcpy(all+len, d, n); len += n; all[len++] = '\n'; }
    free(d);
  }
  answer(fd, "text/plain", all, len);
  free(all);
}

static void on_crash(int sig) {
  notify("Ultimate IPTV: %s", strsignal(sig));
  _exit(1);
}

int main(void) {
  struct sockaddr_in at = {0};
  struct timeval wait = {5, 0};
  int s, on = 1, err;
  pid_t old;

  signal(SIGSEGV, on_crash); signal(SIGBUS, on_crash); signal(SIGILL, on_crash); signal(SIGABRT, on_crash); signal(SIGSYS, on_crash);
  signal(SIGPIPE, SIG_IGN);
  syscall(SYS_thr_set_name, -1, NAME);
  for(int i=0; i<5 && (old=find_pid(NAME)) > 0; i++) { kill(old, SIGKILL); sleep(1); }

  mkdir(DATA, 0755);
  if(freopen(DATA "/starter.txt", "w", stdout)) { setvbuf(stdout, 0, _IOLBF, 0); dup2(fileno(stdout), 2); }
  printf("Ultimate IPTV starter " APP_VERSION ", firmware %x\n", kernel_get_fw_version());

  sceUserServiceInitialize(0);
  kernel_set_ucred_authid(-1, 0x4801000000000013L);
  if(write_file(DATA "/ultimateiptv.elf", app_elf, app_elf_end)) { notify("Ultimate IPTV: opslaan op de PS5 lukt niet (%s)", strerror(errno)); return 1; }
  err = sceAppInstUtilInitialize();
  if(!err) err = make_tile();
  printf("tile: %x\n", err);

  if((s=socket(AF_INET, SOCK_STREAM, 0)) < 0) { perror("socket"); return 1; }
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  at.sin_family = AF_INET; at.sin_port = htons(PORT); at.sin_addr.s_addr = htonl(INADDR_ANY);
  if(bind(s, (struct sockaddr*)&at, sizeof(at)) || listen(s, 4)) { perror("port"); notify("Ultimate IPTV: poort %d is bezet", PORT); return 1; }

  notify("Ultimate IPTV " APP_VERSION " wordt gestart");
  if(start_app()) notify("Ultimate IPTV: starten lukt niet");

  while(1) {
    char in[2048];
    int c = accept(s, 0, 0);
    ssize_t n;
    if(c < 0) { sleep(1); continue; }
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
    n = recv(c, in, sizeof(in)-1, 0);
    in[n > 0 ? n : 0] = 0;
    if(!strncmp(in, "GET /log ", 9)) log_files(c);
    else if(!strncmp(in, "GET / ", 6)) {                /* the tile on the home screen opens this address */
      static const char page[] = "<!doctype html><meta charset=utf-8><body style='background:#0f0c0b;color:#f6f1ec;font:48px sans-serif;text-align:center;padding-top:40vh'>Ultimate <b style='color:#ff9a4d'>IPTV</b>";
      answer(c, "text/html", page, sizeof(page)-1);
      close(c); c = -1;
      if(start_app()) notify("Ultimate IPTV: starten lukt niet");
    }
    if(c >= 0) close(c);
  }
}
