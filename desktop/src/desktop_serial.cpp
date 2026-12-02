// Desktop sim: Serial over TCP, echoed to stdout.
//
// One client at a time (normally the remote viewer).  A new connection replaces the old one.
// stdout gets every byte written to Serial except remote-viewer frame data, which is binary.
#ifdef DESKTOP_SIM

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <string>

#include "desktop_serial.h"

DesktopSerial Serial;

static SOCKET listen_socket = INVALID_SOCKET;
static SOCKET client_socket = INVALID_SOCKET;
static std::deque<uint8_t> input_buffer;

// ---------------------------------------------------------------------------
// stdout echo, with frame data filtered out.
// A frame is: "==START-FRAME==" [w:2][h:2][enc:1][size:4] [size bytes] "==END-FRAME=="
// ---------------------------------------------------------------------------
static const char frame_start_marker[] = "==START-FRAME==";
static const char frame_end_marker[] = "==END-FRAME==";
static const size_t frame_header_size = 9;

enum class EchoState { Text, FrameHeader, FramePayload, FrameEnd };

static EchoState echo_state = EchoState::Text;
static std::string echo_line;
static uint8_t frame_header[frame_header_size];
static size_t frame_header_count = 0;
static uint32_t frame_payload_remaining = 0;
static size_t frame_end_count = 0;

static void echo_flush_line() {
	if (echo_line.empty())
		return;
	fwrite(echo_line.data(), 1, echo_line.size(), stdout);
	echo_line.clear();
}

static void echo_byte(uint8_t byte) {
	switch (echo_state) {
		case EchoState::Text: {
			echo_line.push_back((char)byte);
			const size_t marker_length = sizeof(frame_start_marker) - 1;
			if (
				echo_line.size() >= marker_length
				&& echo_line.compare(echo_line.size() - marker_length, marker_length, frame_start_marker) == 0
			) {
				echo_line.resize(echo_line.size() - marker_length);
				echo_flush_line();
				echo_state = EchoState::FrameHeader;
				frame_header_count = 0;
			} else if (byte == '\n') {
				echo_flush_line();
				fflush(stdout);
			}
			break;
		}
		case EchoState::FrameHeader:
			frame_header[frame_header_count++] = byte;
			if (frame_header_count == frame_header_size) {
				memcpy(&frame_payload_remaining, &frame_header[5], sizeof(frame_payload_remaining));
				frame_end_count = 0;
				if (frame_payload_remaining > 0)
					echo_state = EchoState::FramePayload;
				else
					echo_state = EchoState::FrameEnd;
			}
			break;
		case EchoState::FramePayload:
			frame_payload_remaining--;
			if (frame_payload_remaining == 0)
				echo_state = EchoState::FrameEnd;
			break;
		case EchoState::FrameEnd:
			// skip the end marker; give up and go back to text if it isn't there
			if (byte == (uint8_t)frame_end_marker[frame_end_count]) {
				frame_end_count++;
				if (frame_end_count == sizeof(frame_end_marker) - 1)
					echo_state = EchoState::Text;
			} else {
				echo_state = EchoState::Text;
				echo_byte(byte);
			}
			break;
	}
}

// ---------------------------------------------------------------------------
// socket
// ---------------------------------------------------------------------------
static void drop_client(const char *reason) {
	if (client_socket == INVALID_SOCKET)
		return;
	closesocket(client_socket);
	client_socket = INVALID_SOCKET;
	input_buffer.clear();
	fprintf(stdout, "\n[desktop] viewer disconnected (%s)\n", reason);
	fflush(stdout);
}

void desktop_serial_begin(uint16_t port) {
	WSADATA wsa_data;
	if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
		fprintf(stderr, "[desktop] WSAStartup failed\n");
		return;
	}

	listen_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listen_socket == INVALID_SOCKET) {
		fprintf(stderr, "[desktop] socket() failed: %d\n", WSAGetLastError());
		return;
	}

	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);	// localhost only
	address.sin_port = htons(port);

	if (
		bind(listen_socket, (sockaddr*)&address, sizeof(address)) == SOCKET_ERROR
		|| listen(listen_socket, 1) == SOCKET_ERROR
	) {
		fprintf(stderr, "[desktop] can't listen on port %u: error %d\n", port, WSAGetLastError());
		closesocket(listen_socket);
		listen_socket = INVALID_SOCKET;
		return;
	}

	u_long non_blocking = 1;
	ioctlsocket(listen_socket, FIONBIO, &non_blocking);
	fprintf(stdout, "[desktop] Serial is listening on localhost:%u\n", port);
	fflush(stdout);
}

void desktop_serial_poll() {
	if (listen_socket == INVALID_SOCKET)
		return;

	SOCKET incoming = accept(listen_socket, nullptr, nullptr);
	if (incoming != INVALID_SOCKET) {
		drop_client("replaced by a new connection");
		client_socket = incoming;
		u_long non_blocking = 1;
		ioctlsocket(client_socket, FIONBIO, &non_blocking);
		int no_delay = 1;
		setsockopt(client_socket, IPPROTO_TCP, TCP_NODELAY, (const char*)&no_delay, sizeof(no_delay));
		fprintf(stdout, "\n[desktop] viewer connected\n");
		fflush(stdout);
	}

	if (client_socket == INVALID_SOCKET)
		return;

	char buffer[1024];
	for (;;) {
		int received = recv(client_socket, buffer, sizeof(buffer), 0);
		if (received > 0) {
			input_buffer.insert(input_buffer.end(), buffer, buffer + received);
			continue;
		}
		if (received == 0) {
			drop_client("closed");
		} else if (WSAGetLastError() != WSAEWOULDBLOCK) {
			drop_client("read error");
		}
		break;
	}
}

static void send_to_client(const uint8_t *data, size_t size) {
	const uint32_t give_up_after_ms = 500;
	size_t sent = 0;
	while (client_socket != INVALID_SOCKET && sent < size) {
		int result = send(client_socket, (const char*)data + sent, (int)(size - sent), 0);
		if (result > 0) {
			sent += (size_t)result;
			continue;
		}
		if (WSAGetLastError() != WSAEWOULDBLOCK) {
			drop_client("write error");
			return;
		}
		// the viewer is behind: wait for room, but not forever
		fd_set writable;
		FD_ZERO(&writable);
		FD_SET(client_socket, &writable);
		timeval timeout = { 0, (long)give_up_after_ms * 1000 };
		if (select(0, nullptr, &writable, nullptr, &timeout) <= 0) {
			drop_client("viewer stopped reading");
			return;
		}
	}
}

// ---------------------------------------------------------------------------
// DesktopSerial
// ---------------------------------------------------------------------------
int DesktopSerial::available() {
	desktop_serial_poll();
	return (int)input_buffer.size();
}

int DesktopSerial::read() {
	if (input_buffer.empty())
		desktop_serial_poll();
	if (input_buffer.empty())
		return -1;
	uint8_t byte = input_buffer.front();
	input_buffer.pop_front();
	return byte;
}

int DesktopSerial::peek() {
	if (input_buffer.empty())
		desktop_serial_poll();
	if (input_buffer.empty())
		return -1;
	return input_buffer.front();
}

size_t DesktopSerial::write(uint8_t byte) {
	return write(&byte, 1);
}

size_t DesktopSerial::write(const uint8_t *buffer, size_t size) {
	for (size_t i = 0; i < size; i++)
		echo_byte(buffer[i]);
	send_to_client(buffer, size);
	return size;
}

void DesktopSerial::flush() {
	fflush(stdout);
}

#endif
