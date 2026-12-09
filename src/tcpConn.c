#include "tcpConn.h"

#include "logger.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

Socket TCP_initialize_server(const unsigned short port, const char IPv) {

	// switch the code on the protocol
	auto protocol_version = IPv == 6 ? AF_INET6 : AF_INET;

	// create the server socket descriptor, return -1 on failure
	auto server_socket = socket(
	    protocol_version,            // IPvx
	    SOCK_STREAM | SOCK_NONBLOCK, // reliable conn, multiple communication per socket, non blocking accept
	    IPPROTO_TCP);                // Tcp protocol

	if (server_socket == INVALID_SOCKET) {
		llog(LOG_FATAL, "[TCP] Impossible to create server Socket: %s\n", strerror(errno));
		return INVALID_SOCKET;
	}

	llog(LOG_DEBUG, "[TCP] Created server socket\n");

	int  enable    = 1;
	auto ss_option = setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(int));

	if (ss_option == -1) {
		llog(LOG_ERROR, "[TCP] Could not set reusable address for the server socket: %s\n", strerror(errno));
	} else {
		llog(LOG_DEBUG, "[TCP] Set REUSEADDR for the server socket\n");
	}

	// bind the socket	Reason: "activate the socket"
	// return -1 on failure
	int errcode;

	if (IPv == 6) {

		// sockaddr_in serverAddr;
		struct sockaddr_in6 server_addr_6 = {};
		server_addr_6.sin6_family         = AF_INET6;    // again IPv6
		server_addr_6.sin6_addr           = in6addr_any; // again IPv6
		server_addr_6.sin6_port           = htons(port); // change to network byte order since its needed internally,
		// network byte order is Big Endian, this machine is Little Endian

		errcode = bind(server_socket, (struct sockaddr *)(&server_addr_6), sizeof(server_addr_6));
	} else {
		// sockaddr_in serverAddr;
		struct sockaddr_in server_addr_4 = {};
		server_addr_4.sin_family         = AF_INET;     // again IPv4
		server_addr_4.sin_addr.s_addr    = INADDR_ANY;  // accept any type of ipv4 address
		server_addr_4.sin_port           = htons(port); // change to network byte order since its needed internally,
		// network byte order is Big Endian, this machine is Little Endian

		errcode = bind(server_socket, (struct sockaddr *)(&server_addr_4), sizeof(server_addr_4));
	}

	if (errcode == -1) {
		llog(LOG_FATAL, "[TCP] Bind failed: %s\n", strerror(errno));
		TCP_close_socket(server_socket);
		return INVALID_SOCKET;
	}

	llog(LOG_DEBUG, "[TCP] Server socket bounded\n");

	// setup this socket to listen for connection, with the queue of SOMAXCONN	Reason: 2^12
	// SOcket
	// MAXimum
	// CONNections
	errcode = listen(server_socket, SOMAXCONN);

	if (errcode == -1) {
		llog(LOG_FATAL, "[TCP] Listening failed.: %s\n", strerror(errno));
		TCP_close_socket(server_socket);
		return INVALID_SOCKET;
	}

	llog(LOG_DEBUG, "[TCP] Socket server creation completed\n");

	if (IPv == 4) {
		llog(LOG_INFO, "[TCP] Server now listening on 0.0.0.0:%d\n", port);
	} else {
		llog(LOG_INFO, "[TCP] Server now listening on [::]:%d\n", port);
	}

	return server_socket;
}

void TCP_terminate(const Socket sck) {

	TCP_shutdown_socket(sck);
	TCP_close_socket(sck);

	llog(LOG_DEBUG, "[TCP] Socket %d terminated\n", sck);
}

void TCP_close_socket(const Socket sck) {

	auto res = close(sck);

	if (res < 0) {
		llog(LOG_ERROR, "[TCP] Could not close socket %d: %s\n", sck, strerror(errno));
	}
}

void TCP_shutdown_socket(const Socket sck) {

	// shutdown for both ReaD and WRite
	auto res = shutdown(sck, SHUT_RDWR);

	if (res < 0) {
		llog(LOG_ERROR, "[TCP] Could not shutdown socket %d: %s\n", sck, strerror(errno));
	}
}

ssize_t TCP_receive_segment(const Socket sck, size_t *stored_size, char **buff) {

	char recvbuf[DEFAULT_BUFLEN];
	// result is the amount of bytes received
	size_t total_bytes_received = *stored_size;

	bool own_buff = *buff == nullptr || *buff == NULL;

	while (true) {

		ssize_t curr_bytes_received = recv(sck, recvbuf, DEFAULT_BUFLEN, 0);

		if (curr_bytes_received < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
				// we are done here
				break;
			}

			if (errno == EINTR) {
				continue;
			}

			llog(LOG_ERROR, "[TCP %d] Failed to receive message: %s\n", sck, strerror(errno));
			*stored_size = total_bytes_received;
			return -1;
		}

		if (curr_bytes_received == 0) {
			llog(LOG_INFO, "[TCP %d] Client sent 0 bytes. The communication has been shut down\n", sck);
			*stored_size = total_bytes_received;
			return -3;
		}

		size_t realloc_sz = (size_t)(curr_bytes_received) + total_bytes_received;
		auto   ptr        = realloc(*buff, realloc_sz);
		if (ptr == NULL) {
			llog(LOG_FATAL, "[ALLOCATION] Allocation returned NULL: %d, %s\n", errno, strerror(errno));
			if (own_buff) {
				free(*buff); // free(NULL) is no op
				*buff        = nullptr;
				*stored_size = 0;
			}
			return -2;
		}
		*buff = ptr;

		memcpy(*buff + total_bytes_received, recvbuf, (size_t)(curr_bytes_received));

		total_bytes_received += (size_t)(curr_bytes_received);

		if (total_bytes_received > MAX_RECEIVED_SIZE) {
			llog(LOG_ERROR, "[SSL] Client sent more than %d Bytes\n", MAX_RECEIVED_SIZE);
			*stored_size = total_bytes_received;
			return -4;
		}
	}

	llog(LOG_INFO, "[TCP %d] Received %ldB from client\n", sck, total_bytes_received);

	auto just_received = (ssize_t)(total_bytes_received - *stored_size);
	*stored_size       = total_bytes_received;
	return just_received;
}

ssize_t TCP_send_segment(const Socket sck, const char *buff, const size_t size) {

	ssize_t       total_bytes_sent = 0;
	struct pollfd send_poll        = {.fd = sck, .events = POLLOUT};
	do {
		auto bytes_sent = send(sck, buff + total_bytes_sent, size - (size_t)(total_bytes_sent), MSG_NOSIGNAL);
		if (bytes_sent < 0) {
			if (errno == ETIMEDOUT) {
				// return whatever was send, the call will decide whether to retry or to give up
				return total_bytes_sent;
			}
			if (errno == EINTR) {
				continue;
			}
			if (errno == EAGAIN || errno == EWOULDBLOCK) {
				int ret = poll(&send_poll, 1, 2500);
				if (ret == 0) {
					return total_bytes_sent;
				}
				continue;
			}
			llog(LOG_ERROR, "[TCP] Failed to send message: %s\n", strerror(errno));
			// anything else is an unrecoverable error
			return -1;
		}
		total_bytes_sent += bytes_sent;

	} while (size != (size_t)(total_bytes_sent));

	llog(LOG_INFO, "[TCP] Sent %ldB to client %d\n", total_bytes_sent, sck);

	return total_bytes_sent;
}

Socket TCP_accept_client(const Socket ssck) {

	struct sockaddr_storage client_address;

	socklen_t client_size = sizeof(client_address);

	Socket client = accept4(ssck, (struct sockaddr *)(&client_address), &client_size, SOCK_NONBLOCK);

	if (client == -1) {
		if (errno == EMFILE) {
			llog(LOG_ERROR, "Reached the system wide limit on how many files can be open at the same time\n");
			return -2;
		}
		if (errno == ENFILE) {
			llog(LOG_WARNING, "Reached the limit on how many files can be open at the same time\n");
		}
		return INVALID_SOCKET;
	}

	char buff[INET6_ADDRSTRLEN + 1] = {};

	// everything fine, communicate on stdout
	if (client_address.ss_family == AF_INET) {
		const struct sockaddr_in *temp = (struct sockaddr_in *)(&client_address);
		llog(LOG_INFO, "[TCP] Accepted client IP %s:%u\n", inet_ntop(AF_INET, &temp->sin_addr, buff, INET6_ADDRSTRLEN), ntohs(temp->sin_port));
	} else {
		const struct sockaddr_in6 *temp = (struct sockaddr_in6 *)(&client_address);
		llog(LOG_INFO, "[TCP] Accepted client IP %s:%u\n", inet_ntop(AF_INET6, &temp->sin6_addr, buff, INET6_ADDRSTRLEN), ntohs(temp->sin6_port));
	}

	return client;
}
