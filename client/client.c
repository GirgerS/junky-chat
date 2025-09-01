#include "stdio.h"
#include "stdlib.h"
#include "stdbool.h"
#include "stdint.h"
#include "assert.h"
#include "errno.h"
#include "string.h"
#include "math.h"

#include "unistd.h"
#include "sys/socket.h"
#include "sys/types.h"
#include "netdb.h"

#include "client.h"
#include "common.h"

bool Connect(Server *server, char *hostname, char *port) {
	struct addrinfo hints = {0};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	
	struct addrinfo *server_info;
	int res = getaddrinfo(hostname, port, &hints, &server_info);

	if (res != 0) {
		fprintf(stderr, "Client: failed to get server info\n");
		return false;
	}

	struct addrinfo *info;
	server->fd = -1;
	for (info=server_info; info; info=info->ai_next) {
		int sockfd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
		if (sockfd == -1) {
			continue;
		}

		fprintf(stderr, "Client: Trying to connect to the server...\n");
		res = connect(sockfd, info->ai_addr, info->ai_addrlen);
		if (res == -1) {
			close(sockfd);	
			continue;
		}

		server->fd = sockfd;
		break;
	}	
	freeaddrinfo(server_info);

	if (server->fd == -1) {
		fprintf(stderr, "Client: failed to connect to the server\n");
		return false;
	}
	fprintf(stderr, "Client: connected to the server\n");
	return true;
}

bool Login(Server *server, User *user) {
	#define BUFFER_SIZE (MESSAGE_SIZE)
	char buffer[BUFFER_SIZE];
	char username[USERNAME_SIZE];

	int32_t username_len;
	/* Getting username */ {
		fprintf(stdout, "Enter your username: ");
		fgets(username, USERNAME_SIZE, stdin);
		username_len = strlen(username) - 1;

		memcpy(user->name, username, username_len);
		user->name_len =  username_len;
	}

	int32_t password_len;
	/* Getting password */ {
		fprintf(stdout, "Enter the password: ");
		fgets(buffer, BUFFER_SIZE, stdin);
		password_len = strlen(buffer) - 1; // last char is '\n'
	}
	
	int32_t payload_len;
	char *payload = CreateLoginMessagePayload(username, username_len, buffer, password_len, &payload_len);
	if (!payload) return false;
		
	int32_t message_len;
	char *message = CreateMessage(MESSAGE_LOGIN, payload_len, payload, &message_len);
	int res = send(server->fd, message, message_len, MSG_NOSIGNAL);
	if (res == 0 || res == -1) {
		fprintf(stderr, "Client: Failed to send message: socket is closed\n");
		return false;
	}
	fprintf(stdout, "Client: Login message is send, waiting for response...\n"); 

	res = recv(server->fd, buffer, BUFFER_SIZE, 0);
	if (res == -1 || res == 0) {	
		fprintf(stdout, "Client: Recieve failed\n"); 
		return false;
	}
	MessageType type;
	int32_t answer_payload_len;
	char *answer_payload;
	bool ok = ReadMessage(buffer, &type, &answer_payload_len, &answer_payload); 
	if (!ok) return false;
			
	LoginMessage answer;
	ParseLoginMessagePayload(answer_payload, answer_payload_len, &answer);	
	bool success = (bool)*(answer.password);
	
	if (!success) fprintf(stdout, "Client: Got incorrect password\n");	
	return success;
}

int64_t FileSize(FILE *file) {
    fseek(file, 0, SEEK_END);
    size_t size = ftell(file);
    fseek(file, 0, SEEK_SET);
    return size;
}

char *ReadEntireFile(FILE *file, int64_t *out_size) {
    int64_t size = FileSize(file);
    char *data = malloc(size * sizeof(char));
    
    if (data == NULL) {
        return data;
    }

    int64_t res = fread(data, sizeof(char), size, file);

    if (res != size) {
        fclose(file);
        free(data);
        return NULL;
    }

    if (out_size != NULL) {
        *out_size = size;
    }

    return data;
}

bool Send(Server *server, MessageBuffer buffer, User user) {
	int32_t available_space = PAYLOAD_SIZE - TEXT_MESSAGE_TEXT_SIZE - TEXT_MESSAGE_USERNAME_SIZE - user.name_len;
	if (buffer.cursor > available_space) {
		buffer.cursor = available_space;
	}

	int32_t payload_len;
	char *payload = CreateTextMessagePayload(0, 0, buffer.mem, buffer.cursor, &payload_len);
	if (!payload) return false;

	int32_t message_len;
	char *message = CreateMessage(MESSAGE_TEXT, payload_len, payload, &message_len);
	int res = send(server->fd, message, message_len, MSG_NOSIGNAL);
	if (res == 0 || res == -1) {
		return false;
	}

	return true;
}

// should make general Send function some day...
bool SendStream(Server *server, MessageType type, char *payload, int64_t payload_len, int64_t remaining_size, int64_t id) {
	assert(type == MESSAGE_START_STREAM || type == MESSAGE_CONTINUE_STREAM);
	int32_t msg_payload_len;
	char *msg_payload;
	if (type == MESSAGE_START_STREAM) {
		msg_payload = CreateStartStreamMessagePayload(payload, payload_len, remaining_size, id, &msg_payload_len);
	} else {
		msg_payload = CreateStreamMessagePayload(payload, payload_len, remaining_size, id, &msg_payload_len);
	}

	if (!msg_payload) {
		return false;
	}

	int32_t message_len;
	char *message = CreateMessage(type, msg_payload_len, msg_payload, &message_len);

	int res = send(server->fd, message, message_len, MSG_NOSIGNAL);
	if (res == 0 || res == -1) {
		return false;
	}

	return true;
}

bool SendData(Server *server, User user, WINDOW *messages, char *data, int64_t data_len) {
	(void)user;
	const int64_t id = 0;// removeme: Should change this to UNIQUE IDENTIFIER :-)
	const int64_t max_size = STREAM_MESSAGE_MAX_PAYLOAD_SIZE;

	char *data_iter = data;	
	int64_t remaining_size = data_len;
	int64_t reads_count = ceil((float)data_len / (float)STREAM_MESSAGE_MAX_PAYLOAD_SIZE);

	wprintw(messages, "Client: Messages count: %ld\n", reads_count);

	if (reads_count == 0)  {
		return false;
	}

	int64_t to_send = max_size < remaining_size ? max_size : remaining_size;
	assert(SendStream(server, MESSAGE_START_STREAM, data_iter, to_send, remaining_size, id));
	data_iter += to_send;	
	remaining_size -= to_send;

	for (int64_t i=0;i<reads_count-1;++i) {	
		to_send = max_size < remaining_size ? max_size : remaining_size;
		assert(SendStream(server, MESSAGE_CONTINUE_STREAM, data_iter, to_send, remaining_size, id));
		data_iter += to_send;	
		remaining_size -= to_send;
	}

	return true;
}

bool SendFilename(Server *server, char *filename, int32_t filename_len) {	
	int32_t payload_len;
	char *payload = CreateFileMessagePayload(filename, filename_len, &payload_len);

	int32_t message_len;
	char *message = CreateMessage(MESSAGE_FILE, payload_len, payload, &message_len);

	int res = send(server->fd, message, message_len, MSG_NOSIGNAL);
	if (res == 0 || res == -1) {
		return false;
	}

	return true;
}

bool SendFile(Server *server, User user, WINDOW *messages, char *filename, int64_t filename_len) {	
	char *null_terminated_filename = malloc(filename_len + 1);	
	memcpy(null_terminated_filename, filename, filename_len);
	null_terminated_filename[filename_len] = '\0';

	FILE *file = fopen(null_terminated_filename, "r");
	if (!file) {
		free(null_terminated_filename);
		return false;
	}

	int64_t file_size;
	char *file_data = ReadEntireFile(file, &file_size);
	if (!file_data) {
		fclose(file);
		free(null_terminated_filename);
		return false;
	}

	bool ok = SendFilename(server, filename, filename_len);
	if (!ok) {
		fclose(file);	
		free(null_terminated_filename);
		free(file_data);
		return false;
	}
	ok = SendData(server, user, messages, file_data, file_size);

	fclose(file);	
	free(null_terminated_filename);
	free(file_data);

	return ok;	
}
