#ifndef ADVCLIENT
#define ADVCLIENT

#include "common.h"
#include "ncurses.h" // removeme

typedef struct {
	int64_t cursor;
	char mem[MESSAGE_SIZE];
} MessageBuffer;

typedef struct {
	int fd;
} Server;

typedef struct  {
	char name[USERNAME_SIZE];
	int32_t name_len;	
} User;

bool Connect(Server *server, char *hostname, char *port);
bool Login(Server *server, User *user);
bool Send(Server *server, MessageBuffer buffer, User user);
bool SendData(Server *server, User user, WINDOW *messages, char *data, int64_t data_len);
bool SendFilename(Server *server, char *filename, int32_t filename_len);
bool SendFile(Server *server, User user, WINDOW *messages, char *filename, int64_t filename_len);

#endif
