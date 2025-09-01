#ifndef COMMON
#define COMMON

// IMPORTANT NOTE: send and recv ARE NOT ATOMIC. It means that one send() might be split bewteen multiple recv's. It means that out file transfer(and ALL other operations) are no reliable, as they expect that these operations are atomic.
// -- fixed

// TODO LIST:
// IMPORTANT: make thorough message buffer tests, as I feel like there are some bugs remaining here and there
// make message queue, so chat can be restored when new users are connected
// make downloading files possible
// make unique stream id generator(time will be sufficient, actually)
//
 

#define MESSAGE_SIZE 1024*128
#define MESSAGE_HEADER_SIZE 8
#define PAYLOAD_SIZE MESSAGE_SIZE - MESSAGE_HEADER_SIZE
#define USERNAME_SIZE 128
#define MAX_STREAM_SIZE 1024 * 1024 * 1024
#define MAX_FILENAME_SIZE (PAYLOAD_SIZE - sizeof(int32_t)) // volatile

typedef enum {
	// CLIENT: MESSAGE_LOGIN has default payload(see below)
	// SERVER: MESSAGE_LOGIN has nothing inside usename, and success code(1 for success, failure otherwise) insude password
	MESSAGE_LOGIN = 0,
	MESSAGE_TEXT = 1,
	MESSAGE_USERNAME = 2,
	MESSAGE_PING = 3,
	MESSAGE_START_STREAM = 4,
	MESSAGE_CONTINUE_STREAM = 5,
	MESSAGE_FILE = 6,
	
	TOTAL_MESSAGE_TYPE_COUNT
} MessageType;

/*
 	(Перевода не будет)
	MESSAGE FORMAT 
	(in bits)
	
        0          31 32        63 64   64 + len
	|MessageType| |PayloadLen| |Payload|
*/

int32_t MessageSizeFromPayloadSize(int32_t payload_size);
char *CreateMessage(MessageType type, int32_t payload_len, char *payload, int32_t *message_len);
bool ReadMessage(char *message, MessageType *type, int32_t *payload_len, char **payload);

#define LOGIN_MESSAGE_USERNAME_SIZE 4
#define LOGIN_MESSAGE_PASSWORD_SIZE 4
typedef struct {
	char *username;
	char *password;

	int32_t password_len;
	int32_t username_len;
} LoginMessage;
char *CreateLoginMessagePayload(char *username, int32_t username_len, char *password, int32_t password_len, int32_t *payload_len);
bool ParseLoginMessagePayload(char *payload, int32_t payload_len, LoginMessage *message);

#define TEXT_MESSAGE_USERNAME_SIZE 4
#define TEXT_MESSAGE_TEXT_SIZE 4
typedef struct {
	char *username;
	char *text;

	int32_t username_len;
	int32_t text_len;
} TextMessage;
char *CreateTextMessagePayload(char *username, int32_t username_len, char *text, int32_t text_len, int32_t *payload_len);
bool ParseTextMessagePayload(char *payload, int32_t payload_len, TextMessage *message);


// Do I need end stream message? I guess it is redundant, as we can find out if stream has ended or not without it
#define START_STREAM_MESSAGE_TOTAL_STREAM_SIZE 4
#define START_STREAM_MESSAGE_ID_SIZE 4
#define START_STREAM_MESSAGE_PAYLOAD_SIZE 4
typedef struct {
	char *payload;

	int32_t total_stream_size; // TOTAL amount of bytes that to be transfered, across ALL messages with this id
	int32_t stream_id;
	int32_t payload_size;
} StartStreamMessage;

char *CreateStartStreamMessagePayload(char *payload, int32_t payload_size, int32_t total_stream_size, int32_t stream_id, int32_t *size);
bool ParseStartStreamMessagePayload(char *payload, int32_t payload_len, StartStreamMessage *message);

#define STREAM_MESSAGE_PAYLOAD_SIZE   4
#define STREAM_MESSAGE_TOTAL_REMAINING_SIZE 4 
#define STREAM_MESSAGE_ID_SIZE 4 
// SHOULD(if i didn't make stupid changes) work for StreamStartMessage
#define STREAM_MESSAGE_MAX_PAYLOAD_SIZE (PAYLOAD_SIZE - STREAM_MESSAGE_PAYLOAD_SIZE - STREAM_MESSAGE_TOTAL_REMAINING_SIZE - STREAM_MESSAGE_ID_SIZE) 
typedef struct {
	char *payload;

	int32_t total_remaining_size;
	int32_t stream_id;
	int32_t payload_size;
} StreamMessage;

typedef enum {
	STREAM_CONTINUE,
	STREAM_ENDED,
	STREAM_ERROR
} StreamResult;

char *CreateStreamMessagePayload(char *payload, int32_t payload_size, int32_t total_remaining_size, int32_t stream_id, int32_t *size);
bool ParseStreamMessagePayload(char *payload, int32_t payload_size, StreamMessage *message);
StreamResult VerifyStreamMessage(int32_t expected_id, int32_t expected_remaining_size, StreamMessage message);

// filename messages are yet not safe!
// filename occupies first bytes of StreamMessage.payload
typedef struct {
	char *filename;
	int32_t filename_size;
} FileMessage;

char *CreateFileMessagePayload(char *filename, int32_t filename_size, int32_t *out_size);
bool ParseFileMessagePayload(char *payload, int32_t payload_size, FileMessage *message);

#endif
