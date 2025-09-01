// Having separate message builder files feels like i am programming in java...

#ifndef MESSAGE_BUILDER
#define MESSAGE_BUILDER

#include "stdint.h"

typedef struct {
	char *mem;
	int64_t memory_size;
	int64_t cursor;	
} MessageBuilder;

MessageBuilder NewMessageBuilder(char *mem, int64_t memory_size);
void WriteInt32(MessageBuilder *builder, int32_t value);
void WriteBytes(MessageBuilder *builder, char *bytes, int64_t bytes_count);

typedef struct {
	char *data;
	int64_t data_size;
	int64_t cursor;
} MessageParser;
MessageParser NewMessageParser(char *data, int64_t data_size);
int32_t ReadInt32(MessageParser *parser);
char *ParserGetCurrentAddress(MessageParser *parser);
void ParserAdvance(MessageParser *parser, int64_t bytes_count);


#endif /* MESSAGE_BUILDER */
