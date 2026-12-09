#include "sslConn.h"

#include "logger.h"

#include <errno.h>
#include <openssl/err.h>
#include <stdio.h>
#include <string.h>
#include <sys/poll.h>

SSL_CTX *SSL_create_context(const char *cert_filename, const char *key_filename) {

	// TLS is the newer version of ssl
	// use SSLv23_server_method() for sslv2, sslv3 and tslv1 compartibility
	auto res = SSL_CTX_new(TLS_server_method());

	// the context could not be created
	if (res == nullptr) {
		ERR_print_errors_fp(stderr);
		llog(LOG_FATAL, "[SSL] Could not create context\n");
		return nullptr;
	}

	SSL_CTX_set_min_proto_version(res, TLS1_3_VERSION);

	llog(LOG_DEBUG, "[SSL] Created context with the best protocol available\n");

	// Load the keys and cetificates

	auto errcode = SSL_CTX_use_certificate_chain_file(res, cert_filename);

	if (errcode != 1) {
		ERR_print_errors_fp(stderr);
		llog(LOG_FATAL, "[SSL] Could not load certificate file '%s'\n", cert_filename);
		SSL_destroy_context(res);
		return nullptr;
	}

	llog(LOG_DEBUG, "[SSL] Loaded server certificate '%s'\n", cert_filename);

	errcode = SSL_CTX_use_PrivateKey_file(res, key_filename, SSL_FILETYPE_PEM);

	if (errcode != 1) {
		ERR_print_errors_fp(stderr);
		llog(LOG_FATAL, "[SSL] Could not load private key file '%s'\n", key_filename);
		SSL_destroy_context(res);
		return nullptr;
	}

	llog(LOG_DEBUG, "[SSL] Loaded server private key '%s'\n", key_filename);

	return res;
}

void SSL_destroy_context(SSL_CTX *ctx) {

	// destroy and free the context
	SSL_CTX_free(ctx);

	llog(LOG_DEBUG, "[SSL] Context destroyed\n");
}

SSL *SSL_create_connection(SSL_CTX *ctx, const Socket client) {

	// ssl is the actual struct that hold the connectiondata
	auto res = SSL_new(ctx);

	// the conn failed
	if (res == NULL) {
		ERR_print_errors_fp(stderr);
		llog(LOG_ERROR, "[SSL] Could not create a connection\n");
		return nullptr;
	}

	llog(LOG_DEBUG, "[SSL] Created new connection\n");

	auto err = SSL_set_fd(res, client);
	if (err != 1) {
		ERR_print_errors_fp(stderr);
		llog(LOG_ERROR, "[SSL] Could not set the tcp client fd to the ssl connection\n");
		SSL_destroy_connection(res, client);
		return nullptr;
	}

	llog(LOG_DEBUG, "[SSL] Connection linked to the socket\n");

	llog(LOG_INFO, "[SSL] Successfully created and linked a connection to the client socket %d\n", client);

	return res;
}

void SSL_destroy_connection(SSL *ssl, Socket sck) {

	// close the connection and free the data in the struct
	if (SSL_is_init_finished(ssl)) {
		SSL_shutdown(ssl);
	}
	TCP_terminate(sck);
	SSL_free(ssl);
	ERR_clear_error();

	llog(LOG_DEBUG, "[SSL] Connection destroyed\n");
}

ssize_t SSL_receive_record(SSL *ssl, Socket sck, size_t *stored_size, char **buff) {

	char recvbuf[DEFAULT_BUFLEN];

	size_t total_bytes_received = *stored_size;

	bool own_buff = *buff == nullptr || *buff == NULL;

	while (true) {

		ERR_clear_error();
		int curr_bytes_received = SSL_read(ssl, recvbuf, DEFAULT_BUFLEN);

		if (curr_bytes_received > 0) {
			size_t realloc_sz = (size_t)(curr_bytes_received) + total_bytes_received;
			auto   ptr        = (char *)(realloc(*buff, realloc_sz));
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

			// realloc takes care of moving the data already present at the old location
			memcpy(*buff + total_bytes_received, recvbuf, (size_t)(curr_bytes_received));

			total_bytes_received += (size_t)(curr_bytes_received);

			if (total_bytes_received > MAX_RECEIVED_SIZE) {
				llog(LOG_ERROR, "[SSL] Client sent more than %d Bytes\n", MAX_RECEIVED_SIZE);
				*stored_size = total_bytes_received;
				return -4;
			}

			continue;
		}

		auto errcode = SSL_get_error(ssl, curr_bytes_received);
		if (errcode == SSL_ERROR_WANT_READ) { // like E_WOULD_BLOCK
			break;
		}

		if (errcode == SSL_ERROR_WANT_WRITE) { // wants to renegotiate ssl, wait until it's writeable
			struct pollfd write_poll = {.fd = sck, .events = POLLOUT};
			auto          ret        = poll(&write_poll, 1, 2500);
			if (ret == 0) {
				*stored_size = total_bytes_received;
				return -1;
			}
			continue;
		}

		if (errcode == SSL_ERROR_ZERO_RETURN || (errcode == SSL_ERROR_SSL && ERR_GET_REASON(ERR_peek_error()) == SSL_R_UNEXPECTED_EOF_WHILE_READING)) {
			llog(LOG_DEBUG, "[SSL] Read halted. Client stopped sending data\n");
			*stored_size = total_bytes_received;
			return -3;
		}

		char temp[257] = {};
		ERR_error_string_n(ERR_peek_error(), temp, 256);
		llog(LOG_FATAL, "[SSL] The SSL library encountered a fatal error: %s\n", temp);
		*stored_size = total_bytes_received;
		return -1;
	}

	llog(LOG_INFO, "[SSL] Received %ldB from connection\n", total_bytes_received);

	auto just_received = (ssize_t)(total_bytes_received - *stored_size);
	*stored_size       = total_bytes_received;
	return just_received;
}

ssize_t SSL_send_record(SSL *ssl, Socket sck, const char *buff, const size_t size) {

	ssize_t total_bytes_sent = 0;

	do {
		size_t bytes_sent = 0;
		ERR_clear_error();
		int err = SSL_write_ex(ssl, buff, size, &bytes_sent);
		total_bytes_sent += (ssize_t)(bytes_sent);

		if (err == 1) {
			break;
		}
		auto errcode = SSL_get_error(ssl, err);
		if (errcode == SSL_ERROR_WANT_WRITE) {
			struct pollfd write_poll = {.fd = sck, .events = POLLOUT};
			auto          ret        = poll(&write_poll, 1, 2500);
			if (ret == 0) {
				return total_bytes_sent;
			}
			continue;
		}

		if (errcode == SSL_ERROR_WANT_READ) { // wants to renegotiate ssl, wait until it's writeable
			struct pollfd read_poll = {.fd = sck, .events = POLLIN};
			auto          ret       = poll(&read_poll, 1, 2500);
			if (ret == 0) {
				return total_bytes_sent;
			}
			continue;
		}

		char temp[257] = {};
		ERR_error_string_n(ERR_peek_error(), temp, 256);
		llog(LOG_FATAL, "[SSL] The SSL library encountered a fatal error: %s\n", temp);
		return -1;
	} while (true);

	llog(LOG_INFO, "[SSL] Sent %ldB of data to client\n", total_bytes_sent);

	return (ssize_t)(total_bytes_sent);
}

int SSL_accept_client(SSL *ssl, Socket sck) {

	do {

		ERR_clear_error();
		auto res = SSL_accept(ssl);

		if (res == 1) {
			break;
		}

		auto errcode = SSL_get_error(ssl, res);

		auto timeout = -1;

		if (errcode == SSL_ERROR_WANT_READ) {
			struct pollfd read_poll = {.fd = sck, .events = POLLIN};
			timeout                 = poll(&read_poll, 1, 100);
			if (timeout != 0) {
				continue;
			}
		}
		if (errcode == SSL_ERROR_WANT_WRITE) {
			struct pollfd write_poll = {.fd = sck, .events = POLLOUT};
			timeout                  = poll(&write_poll, 1, 100);
			if (timeout != 0) {
				continue;
			}
		}

		if (timeout == 0) {
			llog(LOG_DEBUG, "[SSL] Accept timed out. Skipping client\n");
		} else {
			char temp[257] = {};
			ERR_error_string_n(ERR_peek_error(), temp, 256);
			llog(LOG_DEBUG, "[SSL] Accept failed with: %s\n", temp);
		}
		llog(LOG_ERROR, "[SSL] Could not accept ssl connection\n");
		ERR_clear_error();
		return -1;
	} while (true);

	llog(LOG_INFO, "[SSL] Accepted secure connection\n");
	return 0;
}
