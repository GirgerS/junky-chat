#include "message_builder.h"
#include "stdint.h"
#include "string.h"
#include "assert.h"

MessageBuilder NewMessageBuilder(char *mem, int64_t memory_size) {
	assert((mem && memory_size));

	MessageBuilder res;	
	res.mem = mem;
	res.memory_size = memory_size;
	res.cursor = 0;

	return res;
}

void WriteInt32(MessageBuilder *builder, int32_t value) {
	assert(builder);
	assert(builder->cursor + (int64_t)sizeof(int32_t) <= builder->memory_size);

	*((int32_t*)(builder->mem + builder->cursor)) = value;
	
	builder->cursor += sizeof(int32_t);
}

void WriteBytes(MessageBuilder *builder, char *bytes, int64_t bytes_count) {
	assert(builder);
	assert(builder->cursor + bytes_count <= builder->memory_size);
	
	memcpy(builder->mem + builder->cursor, bytes, bytes_count);

	builder->cursor += bytes_count;
}

MessageParser NewMessageParser(char *data, int64_t data_size) {
	MessageParser parser;
	parser.data = data; 
	parser.data_size = data_size;
	parser.cursor = 0;

	return parser;
}

int32_t ReadInt32(MessageParser *parser) {
	assert(parser->data);
	assert(parser->cursor + (int64_t)sizeof(int32_t) <= parser->data_size);

	int32_t res = *((int32_t*)(parser->data + parser->cursor));
	parser->cursor += sizeof(int32_t);	
	
	return res;
}

char *ParserGetCurrentAddress(MessageParser *parser) {
	return parser->data + parser->cursor;
}

// there is a dillema: do I allow ParserAdvance to advance PAST data_size, or not?
#include "stdio.h"
void ParserAdvance(MessageParser *parser, int64_t bytes_count) {
	assert(parser->cursor + bytes_count <= parser->data_size);
	parser->cursor += bytes_count; 
}
