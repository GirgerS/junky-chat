#ifndef COMMON_CODE
#define COMMON_CODE

#include "assert.h"
#include "stdbool.h"
#include "stdint.h"
#include "stdio.h"
#include "string.h"

#include "common.h"
#include "message_builder.h"

// i may add something like struct Message
int32_t MessageSizeFromPayloadSize(int32_t payload_size) {
	return MESSAGE_HEADER_SIZE + payload_size;
}

static char message_buffer[MESSAGE_SIZE];
char *CreateMessage(MessageType type, int32_t payload_len, char *payload, int32_t *message_len) {
	if (payload_len > PAYLOAD_SIZE) {
		fprintf(stderr, "COMMON: Payload is too long. Trimming it.\n");
		payload_len = PAYLOAD_SIZE;
	}

	memset(message_buffer, 0, sizeof(message_buffer));

	MessageBuilder builder = NewMessageBuilder(message_buffer, sizeof message_buffer);	
	WriteInt32(&builder, (int32_t)type);
	WriteInt32(&builder, payload_len);
	WriteBytes(&builder, payload, payload_len);

	if (message_len) {
		*message_len = MessageSizeFromPayloadSize(payload_len);
	}

	return builder.mem;
}

bool ReadMessage(char *message, MessageType *type, int32_t *payload_len, char **payload) {
	assert(message && type && payload_len && payload);

	MessageParser parser = NewMessageParser(message, MESSAGE_SIZE);
	int32_t message_type = ReadInt32(&parser);	
	int32_t message_payload_len = ReadInt32(&parser);	
	if (message_payload_len > PAYLOAD_SIZE) {
		fprintf(stderr, "MAX: %d, GOT: %d\n", PAYLOAD_SIZE, message_payload_len);
		return false;
	}
	char *load = ParserGetCurrentAddress(&parser);

	*type = message_type;
	*payload_len = message_payload_len;
	*payload = load;
	return true;	
}

static char payload_buffer[PAYLOAD_SIZE];
char *CreateLoginMessagePayload(char *username, int32_t username_len, char *password, int32_t password_len, int32_t *payload_len) {
	assert(password && payload_len);
	if (username_len) assert(username);

	int32_t len = LOGIN_MESSAGE_USERNAME_SIZE + LOGIN_MESSAGE_PASSWORD_SIZE + username_len + password_len;
	if (len > PAYLOAD_SIZE) {
		return 0;
	}

	MessageBuilder builder = NewMessageBuilder(payload_buffer, sizeof payload_buffer);
	WriteInt32(&builder, username_len);
	WriteInt32(&builder, password_len);
	WriteBytes(&builder, username, username_len);	
	WriteBytes(&builder, password, password_len);

	*payload_len = len;
	return builder.mem;
}


bool ParseLoginMessagePayload(char *payload, int32_t payload_len, LoginMessage *message) {
	assert(message && payload);
	if (payload_len < 2 || payload_len > MESSAGE_SIZE) {
		return false;
	}

	MessageParser parser = NewMessageParser(payload, payload_len);
	message->username_len = ReadInt32(&parser);
	message->password_len = ReadInt32(&parser);

	int32_t bytes_to_read = LOGIN_MESSAGE_USERNAME_SIZE + LOGIN_MESSAGE_PASSWORD_SIZE + message->username_len + message->password_len;
	if (bytes_to_read > PAYLOAD_SIZE) return false; 	
	if (bytes_to_read != payload_len) return false;

	message->username = ParserGetCurrentAddress(&parser);	
	ParserAdvance(&parser, message->username_len);

	// Client might send username that is too long. We are reading it as it,but then marking correct length in LoginMessage  	
	if (message->username_len > USERNAME_SIZE) message->username_len = USERNAME_SIZE;	

	message->password = ParserGetCurrentAddress(&parser);
	return true;
}

// Copypasta from login messages, but I don't want to make such unnessesary dependency now
char *CreateTextMessagePayload(char *username, int32_t username_len, char *text, int32_t text_len, int32_t *payload_len) {
	if (text_len) assert(text);
	if (username_len) assert(username);

	int32_t len = TEXT_MESSAGE_USERNAME_SIZE + TEXT_MESSAGE_TEXT_SIZE + username_len + text_len;
	if (len > PAYLOAD_SIZE) {
		return false;		
	}

	MessageBuilder builder = NewMessageBuilder(payload_buffer, sizeof payload_buffer);
	WriteInt32(&builder, username_len);
	WriteInt32(&builder, text_len);
	WriteBytes(&builder, username, username_len);
	WriteBytes(&builder, text, text_len);

	*payload_len = len;
	return builder.mem;
}

bool ParseTextMessagePayload(char *payload, int32_t payload_len, TextMessage *message) {
#if 1
	assert(message && payload);
	if (payload_len < 2 || payload_len > MESSAGE_SIZE) {
		return false;
	}

	MessageParser parser = NewMessageParser(payload, payload_len);
	message->username_len = ReadInt32(&parser);
	message->text_len = ReadInt32(&parser);

	int32_t bytes_to_read = TEXT_MESSAGE_USERNAME_SIZE + TEXT_MESSAGE_TEXT_SIZE + message->username_len + message->text_len;
	if (bytes_to_read > PAYLOAD_SIZE) return false; 	
	if (bytes_to_read != payload_len) return false;

	message->username = ParserGetCurrentAddress(&parser);	
	ParserAdvance(&parser, message->username_len);

	// Client might send username that is too long. We are reading it as it,but then marking correct length in LoginMessage  	
	if (message->username_len > USERNAME_SIZE) message->username_len = USERNAME_SIZE;	

	message->text = ParserGetCurrentAddress(&parser);
	return true;
#else
	assert(message && payload);
	if (payload_len < 2 || payload_len > MESSAGE_SIZE) {
		return false;
	}

	message->username_len = *((int32_t*)payload);
	payload += LOGIN_MESSAGE_USERNAME_SIZE;
	message->text_len = *((int32_t*)payload);	
	payload += LOGIN_MESSAGE_PASSWORD_SIZE;

	int32_t read_len = TEXT_MESSAGE_USERNAME_SIZE + TEXT_MESSAGE_TEXT_SIZE + message->username_len + message->text_len;
	if (read_len > PAYLOAD_SIZE) return false;
	if (read_len != payload_len) return false;

	message->username = payload;
	payload += message->username_len;
	if (message->username_len > USERNAME_SIZE) {
		message->username_len = USERNAME_SIZE;	
	}

	message->text = payload;
	return true;
#endif
}

char *CreateStartStreamMessagePayload(char *payload, int32_t payload_size, int32_t total_stream_size, int32_t stream_id, int32_t *size) {
	assert(payload && size);
	MessageBuilder builder = NewMessageBuilder(payload_buffer, sizeof payload_buffer);

	WriteInt32(&builder, total_stream_size);
	WriteInt32(&builder, stream_id);
	WriteInt32(&builder, payload_size);
	WriteBytes(&builder, payload, payload_size);

	*size = builder.cursor;
	return builder.mem;
}

bool ParseStartStreamMessagePayload(char *payload, int32_t payload_len, StartStreamMessage *message) {
	assert(message && payload);
	MessageParser parser = NewMessageParser(payload, payload_len);

	message->total_stream_size = ReadInt32(&parser);
	if (message->total_stream_size > MAX_STREAM_SIZE) return false; 

	message->stream_id = ReadInt32(&parser);
	message->payload_size = ReadInt32(&parser);
	if (message->payload_size > STREAM_MESSAGE_MAX_PAYLOAD_SIZE) return false;

	message->payload = ParserGetCurrentAddress(&parser);	

	return true;
}

char *CreateStreamMessagePayload(char *payload, int32_t payload_size, int32_t total_remaining_size, int32_t stream_id, int32_t *size) {
	assert(payload && size);	
	MessageBuilder builder = NewMessageBuilder(payload_buffer, sizeof payload_buffer);
	
	WriteInt32(&builder, total_remaining_size);
	WriteInt32(&builder, stream_id);
	WriteInt32(&builder, payload_size);
	WriteBytes(&builder, payload, payload_size);

	*size = builder.cursor;
	return builder.mem;
}

bool ParseStreamMessagePayload(char *payload, int32_t payload_size, StreamMessage *message) {
	assert(message && payload);
	MessageParser parser = NewMessageParser(payload, payload_size);

	message->total_remaining_size = ReadInt32(&parser);
	message->stream_id = ReadInt32(&parser);
	message->payload_size = ReadInt32(&parser);

	if (message->payload_size > STREAM_MESSAGE_MAX_PAYLOAD_SIZE) return false;
	message->payload = ParserGetCurrentAddress(&parser);	

	return true;
}

StreamResult VerifyStreamMessage(int32_t expected_id, int32_t expected_remaining_size, StreamMessage message) {
	if (expected_id != message.stream_id) return STREAM_ERROR;
	if (expected_remaining_size != message.total_remaining_size) return STREAM_ERROR;

	bool last_message = message.total_remaining_size == message.payload_size;
	if (message.total_remaining_size < PAYLOAD_SIZE && !last_message) return STREAM_ERROR;

	if (last_message) return STREAM_ENDED;

	return STREAM_CONTINUE;
}

char *CreateFileMessagePayload(char *filename, int32_t filename_size, int32_t *out_size) {
	assert(filename && out_size);
	if (filename_size > (int32_t)MAX_FILENAME_SIZE) {
		return 0;
	}

	MessageBuilder builder = NewMessageBuilder(payload_buffer, sizeof payload_buffer);
	WriteInt32(&builder, filename_size);
	WriteBytes(&builder, filename, filename_size);

	*out_size = builder.cursor;
	return builder.mem;	
}

bool ParseFileMessagePayload(char *payload, int32_t payload_size, FileMessage *message) {
	assert(payload && message);	

	MessageParser parser = NewMessageParser(payload, payload_size);	
	message->filename_size = ReadInt32(&parser);
	
	if (message->filename_size > (int32_t)MAX_FILENAME_SIZE) {
		return false;
	}

	message->filename = ParserGetCurrentAddress(&parser);

	return true;	
}

#endif
