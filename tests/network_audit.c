// SPDX-License-Identifier: Apache-2.0
// Test-only socket instrumentation for this application's verification processes.
#define _GNU_SOURCE
#include <sys/socket.h>
#include <netdb.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>
static void record(const char *operation) {
  const char *path=getenv("GENE_NETWORK_LOG");if(!path)return;
  FILE *file=fopen(path,"a");if(file){fprintf(file,"%s\n",operation);fclose(file);}
}
static int internet(int family){return family==AF_INET||family==AF_INET6;}
#ifdef __APPLE__
#define WRAP(name) gene_##name
#define REAL(name) name
#define INTERPOSE(name) __attribute__((used)) static struct {const void *replacement;const void *original;} gene_interpose_##name __attribute__((section("__DATA,__interpose")))={(const void*)gene_##name,(const void*)name};
#else
#define WRAP(name) name
#define REAL(name) real_##name
#define INTERPOSE(name)
static int (*real_socket)(int,int,int);
static int (*real_connect)(int,const struct sockaddr*,socklen_t);
__attribute__((constructor)) static void initialize(void){real_socket=dlsym(RTLD_NEXT,"socket");real_connect=dlsym(RTLD_NEXT,"connect");}
#endif
int WRAP(socket)(int family,int type,int protocol){if(internet(family)){record("internet socket attempted (denied)");errno=ENETDOWN;return -1;}return REAL(socket)(family,type,protocol);}
int WRAP(connect)(int fd,const struct sockaddr *address,socklen_t length){if(address&&internet(address->sa_family)){record("internet connect attempted (denied)");errno=ENETDOWN;return -1;}return REAL(connect)(fd,address,length);}
int WRAP(getaddrinfo)(const char *node,const char *service,const struct addrinfo *hints,struct addrinfo **result){record("name resolution attempted (denied)");return EAI_NONAME;}
INTERPOSE(socket)
INTERPOSE(connect)
INTERPOSE(getaddrinfo)
