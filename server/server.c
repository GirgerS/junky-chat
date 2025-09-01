#include "stdio.h"
#include "stdlib.h"
#include "stdbool.h"
#include "stdint.h"
#include "errno.h"
#include "string.h"
#include "assert.h"

#include "unistd.h"
#include "fcntl.h"
#include "sys/socket.h"
#include "sys/types.h"
#include "netdb.h"

#include "common.h"

#define MAX_USER_COUNT 100
#define REST_TIME_MICROSECONDS (int)(1000000.0 * 0.1) 

const char *RECV_FOLDER = "recieve/";
typedef enum {
	LOGGING,
	CONNECTED
} UserStatus;

#define USER_NO_STREAM -1
#define DONT_KNOW_HOW_MANY_BYTES_NEEDED 0
typedef struct {
	int id;
	int fd;
	UserStatus status;		
	char name[USERNAME_SIZE];
	int32_t name_len;

	char message_buffer[MESSAGE_SIZE];
	int64_t bytes_recieved;
	int64_t bytes_needed;

	int64_t stream_id;	
	int64_t stream_remaining_size;
	FILE *file;
} User;

struct {
	int fd;
	User users[MAX_USER_COUNT];	
	int64_t last_id;
	int64_t user_count;
	char *password;
} server;

void AcceptNewUsers() {
	int client_fd = -1;
	struct sockaddr client_info = {0};
	uint32_t client_info_size = sizeof client_info;
	client_fd = accept(server.fd, &client_info, &client_info_size);
	if (client_fd == -1 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
		return;
	}
		
	if (server.user_count >= MAX_USER_COUNT) {
		return;
	}

	User new_user = {0};
	new_user.fd = client_fd;
	new_user.status = LOGGING;
	new_user.id = server.last_id++;
	new_user.stream_id = USER_NO_STREAM;
	new_user.stream_remaining_size = 0;

	server.users[server.user_count++] = new_user;
	fprintf(stderr, "SERVER: Got connection\n");
}

void DisconnectUser(int index) {
	User user = server.users[index];
	assert(server.user_count >= 1);
	server.user_count -= 1;
	server.users[index] = server.users[server.user_count];
	close(user.fd);
}

bool SendLoginResult(User user, bool res) {
	char success_code = res ? 1 : 0; // Is bool 4 byte long here?

	int32_t payload_len;
	char *payload = CreateLoginMessagePayload(0, 0, &success_code, 1, &payload_len);
	assert(payload);

	int32_t message_len;
	char *message = CreateMessage(MESSAGE_LOGIN, payload_len, payload, &message_len);

	int check = send(user.fd, message, message_len, MSG_NOSIGNAL);	
	bool ok = (check == 0 || check == -1) ? false : true; 
	return ok;
}

bool HandleLoginMessage(User *user, int64_t user_index, char *payload, int32_t payload_len) {	
	(void)user_index; //removeme: do i need user index here?
	LoginMessage data;
	bool ok = ParseLoginMessagePayload(payload, payload_len, &data);
	if (!ok) {
		fprintf(stderr, "User(%d) has send invalid message", user->id);
		SendLoginResult(*user, false);
		return false;
	}

	fprintf(stderr, "Connection message: len(%d), usernamelen(%d), user(%.*s), password(%.*s)\n",  payload_len, data.username_len, data.username_len, data.username, data.password_len, data.password);

	if ((size_t)data.password_len != strlen(server.password)) {
		fprintf(stderr, "User(%d) got incorrect password(Or message type)\n", user->id);		
		SendLoginResult(*user, false);
		return false;
	}

	bool strings_are_equal = strncmp(server.password, data.password, data.password_len) == 0;
	if (!strings_are_equal) {
		fprintf(stderr, "User(%d) got incorrect password(Or message type)\n", user->id);		
		SendLoginResult(*user, false);
		return false;
	}	

	fprintf(stderr, "User(%d) got correct password\n", user->id);
	memcpy(user->name, data.username, data.username_len);
	user->name_len = data.username_len;
	user->status = CONNECTED;
	ok = SendLoginResult(*user, true); 
	if (!ok) {
		return false;
	}
	return true;
}


bool HandleTextMessage(User *user, int64_t user_index, char *payload, int32_t payload_len) {
	(void)user_index; //removeme: do i need user index here?
			  
	TextMessage data;
	bool ok = ParseTextMessagePayload(payload, payload_len, &data);
	if (!ok) {
		return false;
	}

	fprintf(stdout, "SERVER: Got text message from (%.*s): '%.*s'\n", user->name_len, user->name, data.text_len, data.text);

	int32_t out_payload_len;
	char *out_payload = CreateTextMessagePayload(user->name, user->name_len, data.text, data.text_len, &out_payload_len);	
	if (!out_payload) {
		fprintf(stderr, "SERVER: Failed create message.");	
		return false;
	}

	int32_t out_message_len;
	char *out_message = CreateMessage(MESSAGE_TEXT, out_payload_len, out_payload, &out_message_len);	

	for (int64_t i=0;i<server.user_count; ++i) {
		User target_user = server.users[i];
		int32_t res = send(target_user.fd, out_message, out_message_len, MSG_NOSIGNAL);		
		if (res == 0 || res == -1) {
			fprintf(stderr, "Failed to send message to user %d\n", target_user.id);
		}
	}
	return true;
}

void EndUserStream(User *user) {
	user->stream_id = USER_NO_STREAM;
	user->stream_remaining_size = 0;
	if (user->file) fclose(user->file);
	user->file = 0;
}

bool HandleStartStreamMessage(User *user, int64_t user_index, char *payload, int32_t payload_len) {
	(void)user_index; //removeme: do i need user index here?
			  
	fprintf(stderr, "SERVER: Got stream start message\n");

	StartStreamMessage data;
	bool ok = ParseStartStreamMessagePayload(payload, payload_len, &data);
	if (!ok) {
		fprintf(stderr, "... but failed to parse it\n");
		return false;
	}
// TODO: there is no such function yet
#if 0
	StreamResult res = VerifyStreamMessage(user->stream_id, user->stream_remaining_size, data);
	if (res == STREAM_ERROR) {	
		DisconnectUser(user_index);
		fprintf(stderr, "... but it was malformed\n");
		return;
	}
#endif

	fprintf(stderr, "SERVER: %d, %d, %d\n", data.total_stream_size, data.stream_id, data.payload_size);

	user->stream_id = data.stream_id;
	user->stream_remaining_size = data.total_stream_size - data.payload_size;
	fwrite(data.payload, sizeof(char), data.payload_size, user->file);

	if (user->stream_remaining_size == 0) EndUserStream(user);

	return true;
}


// this function is copeled with file logic and i am not sure how bad this is.
bool HandleStreamMessage(User *user, int64_t user_index, char *payload, int32_t payload_len) {
	(void)user_index; //removeme: do i need user index here?
		
	fprintf(stderr, "SERVER: Got stream continue message\n");

	StreamMessage data;
	bool ok = ParseStreamMessagePayload(payload, payload_len, &data);
	if (!ok) {
		fprintf(stderr, "... but failed to parse it\n");
		fclose(user->file);
		return false;
	}
	StreamResult res = VerifyStreamMessage(user->stream_id, user->stream_remaining_size, data);
	if (res == STREAM_ERROR) {	
		fprintf(stderr, "... but it was malformed\n");
		fclose(user->file);
		return false;
	}

	fprintf(stderr, "SERVER: %d, %d, %d\n", data.total_remaining_size, data.stream_id, data.payload_size);

	fwrite(data.payload, sizeof(char), data.payload_size, user->file);
	if (res == STREAM_ENDED) EndUserStream(user);	

	user->stream_remaining_size -= data.payload_size;
	return true;
}

// this function is actually system dependent!
bool GetFilenameFromPath(char *path, int64_t path_len, char **filename, int64_t *filename_size) {
	assert(path && filename && filename_size);

	int64_t last = path_len -1;
	if (last < 0) return false;
	if (path[last] == '/') return false; // filename cannot end with '/'

	while (true) {
		if (last == -1) {
			*filename = path; 
			*filename_size = path_len;
			return true; 
		}

		if (path[last] == '/') {
			*filename = path + last + 1;	
			*filename_size = path_len - last - 1;
			return true;
		}

		last -= 1;
	}

}

bool HandleFileMessage(User *user, int64_t user_index, char *payload, int32_t payload_len) {
	(void)user_index;
	if (user->file) {
		fprintf(stderr, "SERVER: user tried to open multiple file. Only one file active file/stream per user is currently supported\n");
		return false;
	}

	FileMessage message;
	bool ok = ParseFileMessagePayload(payload, payload_len, &message);
	if (!ok) return false;
							    
	fprintf(stderr, "SERVER: User(%d) is sending file %.*s\n", user->id, message.filename_size, message.filename); // removeme
														

	char *filename;
	int64_t filename_size;
	ok = GetFilenameFromPath(message.filename, message.filename_size, &filename, &filename_size); // message.filename can containg some path, like send/somethimg.ext.
	if (!ok) return false;



	int64_t recv_folder_len = strlen(RECV_FOLDER);
	char path[MAX_FILENAME_SIZE + recv_folder_len + 1];
	memcpy(path, RECV_FOLDER, recv_folder_len);
	memcpy(path + recv_folder_len, filename, filename_size);
	path[recv_folder_len + filename_size] = '\0';


	fprintf(stderr, "SERVER: opening %s\n\n", path); // removeme

	user->file = fopen(path, "w+");
	if (!user->file) {	
		fprintf(stderr, "SERVER: failed to open %s\n", path);
		return false;
	}

												    
	return true;
}

bool HandleMessage(User *user, int64_t user_index, MessageType type, char *payload, int32_t payload_len) {
	bool res;

	switch(type) {
		case(MESSAGE_LOGIN): 
			res = HandleLoginMessage(user, user_index, payload, payload_len); 
			break;
		case(MESSAGE_TEXT):  
			res = HandleTextMessage(user, user_index, payload, payload_len);
			break;
		case(MESSAGE_START_STREAM): 
			res = HandleStartStreamMessage(user, user_index, payload, payload_len); 
			break;
		case(MESSAGE_CONTINUE_STREAM): 
			res = HandleStreamMessage(user, user_index, payload, payload_len); 
			break;
		case (MESSAGE_FILE):
			res = HandleFileMessage(user, user_index, payload, payload_len);
			break;
		default:
			fprintf(stderr, "SERVER: Got invalid message from user(%d)\n", user->id);
			res = false;
			break;
	}
	return res;
}


// I'm still not so sure how robust this function is. And it should be, as everything on this server relies on it!
void RecieveMessages() {
	for (int64_t i=0; i<server.user_count; ++i) {
		User *user = &(server.users[i]);
		assert(MESSAGE_SIZE - user->bytes_recieved != 0 && "Got nothing to read, but message is full");

		while(true) {
			int bytes_read = recv(user->fd, user->message_buffer + user->bytes_recieved, MESSAGE_SIZE - user->bytes_recieved, MSG_DONTWAIT);

			if (bytes_read == -1 && (errno == EWOULDBLOCK || errno == EAGAIN)) {
				// got no messages
				break;	
			}

			if (bytes_read == 0) {
				DisconnectUser(i);
				break;	
			}
	
			bool should_break = false;
			while (bytes_read > 0) {
				if(user->bytes_recieved + bytes_read < MESSAGE_HEADER_SIZE) {
					assert(user->bytes_needed == DONT_KNOW_HOW_MANY_BYTES_NEEDED);
					user->bytes_recieved += bytes_read;
					break;
				}

				if (user->bytes_needed == DONT_KNOW_HOW_MANY_BYTES_NEEDED) {
					MessageType type;
					int32_t payload_len;
					char *payload;
					ReadMessage(user->message_buffer, &type, &payload_len, &payload);
					if (payload_len > PAYLOAD_SIZE) {
						fprintf(stderr, "SERVER: User %d has tried to send payload that is bigger than maximum payload size\n", user->id);
						DisconnectUser(i);

						should_break = true;
						break;
					}
	
					int32_t message_size = MessageSizeFromPayloadSize(payload_len);
					assert(message_size <= MESSAGE_SIZE);
					user->bytes_needed = message_size;	

				}
			
				if (bytes_read + user->bytes_recieved < user->bytes_needed) {
					user->bytes_recieved += bytes_read;	
					break;
				}
				bytes_read -= (user->bytes_needed - user->bytes_recieved);
				assert(bytes_read >= 0 && "Shouldn't go here if we have not read at least one message");
			
				MessageType type;
				int32_t payload_len;
				char *payload;
				bool message_is_valid = ReadMessage(user->message_buffer, &type, &payload_len, &payload);
				if (!message_is_valid) {
					DisconnectUser(i);
					should_break = true;
					break;
				}	
				if (user->status != CONNECTED && type != MESSAGE_LOGIN) {
					DisconnectUser(i);
					should_break = true;
					return;
				}
				bool ok = HandleMessage(user, i, type, payload, payload_len);
				if (!ok) {
					DisconnectUser(i);
					should_break = true;
					break;
				}

				// if we read past message boundary, make sure to move next message to the start of the buffer
				if (user->bytes_needed < MESSAGE_SIZE && bytes_read > 0) {
					memmove(user->message_buffer, user->message_buffer + user->bytes_needed, bytes_read);			
				}

				user->bytes_recieved = 0;
				user->bytes_needed = DONT_KNOW_HOW_MANY_BYTES_NEEDED;

			}

			if (should_break) break;
		}	
	}
}

void Startup(char *port, char *password) {
	memset(&server, 0, sizeof server);
	server.password = password;

	struct addrinfo hints = {0};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;

	struct addrinfo *server_info;
	int res = getaddrinfo(NULL, port, &hints, &server_info);
	if (res != 0) {
		fprintf(stderr, "Got error getting adress info: %s\n", gai_strerror(res));
		exit(1);
	}

	fprintf(stderr, "Step 1 (Getting server info): Everything is ok...\n");

	bool successfull = false;
	struct addrinfo *info;
	for (info=server_info; info; info = info->ai_next) {
		int sockfd = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
		if (sockfd == -1) {
			continue;
		}

		res = bind(sockfd, info->ai_addr, info->ai_addrlen);
		if (res == -1) {
			close(sockfd);	
			continue;
		}

		successfull = true;
		server.fd = sockfd;
		break;
	}

	if (!successfull) {
		fprintf(stderr, "Step 2: Failed to bind socket\n");	
		exit(1);
	}

	int status = fcntl(server.fd, F_SETFL, fcntl(server.fd, F_GETFL, 0) | O_NONBLOCK);	
	if (status == -1) {
		fprintf(stderr, "Step 2: For some reason failed to make socket non-blocking\n");
		exit(1);
	}

	freeaddrinfo(server_info);

	fprintf(stderr, "Step 2 (Creating socket): Everything is ok...\n");

	res = listen(server.fd, MAX_USER_COUNT);
	if (res == -1) {
		fprintf(stderr, "Step 3 (Startup): Failed to listen\n");
		fprintf(stderr, "Errno: %d\n", errno);
		exit(1);
	}

	fprintf(stderr, "Step 3 (Startup): Ready, set, go...\n");
}

int main(int argc, char **argv) {
	char *port = 0;
	char *password = "";

	if (argc == 2) {
		port = argv[1];
	} 
	else if (argc == 3) {
		port = argv[1];
		password = argv[2];
	}
	else {
		if (argc < 2) {
			fprintf(stderr, "Server: too few arguments\n");
		} else {
			fprintf(stderr, "Server: too many arguments\n");
		}
		fprintf(stderr, "Usage: server <port> <password(optional)>\n");
		exit(0);
	}
	Startup(port, password);
	while (true) {
		// todo: explicitly check if sockets are alive 
		AcceptNewUsers();
		RecieveMessages();
		usleep(REST_TIME_MICROSECONDS);
	}
}

