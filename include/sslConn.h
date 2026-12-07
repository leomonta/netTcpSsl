#pragma once

/*
Thanks to -> https://stackoverflow.com/questions/7698488/turn-a-simple-socket-into-an-ssl-socket
und to -> https://gist.github.com/vedantroy/d2b99d774484cf4ea5165b200888e414
*/

#if defined(__cplusplus)
extern "C" {            // Prevents name mangling of functions
#endif

#include "tcpConn.h"

#include <openssl/ssl.h>

/**
 * create a reference to create SSL objects
 *
 * must later call `SSL_destroy_context` to free up the allocated resources
 *
 * @param[in] cert_filename the file path of the openssl certificate
 * @param[in] key_filename the file path of the openssl key
 */
SSL_CTX *SSL_create_context(const char* cert_filename, const char* key_filename);

/**
 * free up the resources allocated by `SSL_create_context`
 *
 * @param[in] ctx the context to destroy
 */
void SSL_destroy_context(SSL_CTX *ctx);

/**
 * create an ssl connection object through which you can communicate
 *
 * @param[in] ctx the context to create and ssl object
 * @param[in] client the fd for the client you want to connect to
 *
 * @return a pointer to an ssl connection to use for communication
 */
SSL *SSL_create_connection(SSL_CTX *ctx, const Socket client);

/**
 * destroy and free up the resources allocated by the ssl connection
 *
 * @param[in] ssl the ssl connection to destroy
 */
void SSL_destroy_connection(SSL *ssl);

/**
 * receive a record from the given ssl communication and puts it in the given bufffer
 *
 * @param[in] ssl the ssl connection to receive data from
 * @param[in out] buff the address where the received data will be stored
 *
 * @return the number of bytes received, 0 if the client shutdown the connection, -1 if an SSL error occured, -2 if an allocation error occurred
 */
ssize_t SSL_receive_record(SSL *ssl, char **buff);

/**
 * send data through the given ssl connection
 *
 * @param[in] ssl the ssl communication to send data into
 * @param[in] buff the buffer containing the data to send
 * @param[in] size the amount of data to send from `buff`
 *
 * @return the bytes sent -1 if an error occurred
 */
ssize_t SSL_send_record(SSL *ssl, const char *buff, const size_t size);

/**
 * Attempts to accept
 *
 * @param[in] ssl the ssl communication to accept a client one
 * @param[in] sck the tcp scoket linked to the `ssl` object. It should be the one received from `TCP_accept_client`
 *
 * @return 0 on success -1 if an error occurred
 */
int SSL_accept_client(SSL *ssl, Socket sck);

#if defined(__cplusplus)
}
#endif
