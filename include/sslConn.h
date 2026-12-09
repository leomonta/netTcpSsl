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
 * destroy and free up the resources allocated by the ssl connection and closes the socket
 *
 * @param[in] ssl the ssl connection to destroy
 * @param[in] sck the underlying tcp socket to close
 */
void SSL_destroy_connection(SSL *ssl, Socket sck);

/**
 * Appends the data received from the ssl communication into `buff`, and reallocates is if necessary
 *
 * Whether the client has finished sending a message depends on the higher level protocol, as such this functions reads as much data as it can from `sck` and then adds to `stored_size` the amount of bytes received
 * If the data was not complete this same function can be called again specifying the amount of bytes previously received in `stored_size`, (and thus already present in `buff`) to try to receive more data.
 *
 * buff should be freed by the user after it has been used, unless -2 is returned and the value passed to `buff` is `nullptr` or `NULL`. In that case the buffer was created internally and freed internally and its now `nullptr`
 *
 * Since data is read in chunks if the client sends more than 'MAX_RECEIVED_SIZE` Bytes of data the actual amount stored can be higher, nevertheless it is still stored in the `stored_size` parameter 
 *
 * @param[in] ssl the ssl connection to receive data from
 * @param[in] sck the underlying tcp socket linked to the given `ssl` object.
 * @param[in out] stored_size the number of bytes that were already received and present the buff, after the call it contained the new number of bytes received from the client
 * @param[in out] buff the address where the received data will be stored
 *
 * @return the number of bytes received in this call, -4 if the client sent more than `MAX_RECEIVED_SIZE` Bytes, -3 if the client shutdown the connection, -2 if an allocation error occurred, -1 if an unrecoverable error occurred
 */
ssize_t SSL_receive_record(SSL *ssl, Socket sck, ssize_t *stored_size, char **buff);

/**
 * Sends data through the given ssl connection
 *
 * Waits up to 2.5 seconds each time the connection is not ready. If the number of bytes returned is not negative and differs from the amount specified by `size` a timeout occurred
 *
 * If the returned value is different than the given `size` the connection should be closed and not used for sending again.
 *
 * @param[in] ssl the ssl communication to send data into
 * @param[in] sck the underlying tcp socket linked to the given `ssl` object
 * @param[in] buff the buffer containing the data to send
 * @param[in] size the amount of data to send from `buff`
 *
 * @return the number of bytes sent, -1 if an unrecoverable error occurred
 */
ssize_t SSL_send_record(SSL *ssl, const Socket sck, const char *buff, const size_t size);

/**
 * Attempts to accept an ssl connect from a client.
 *
 * This function is not thread safe
 *
 * @param[in] ssl the ssl communication to accept a client one
 * @param[in] sck the tcp socket linked to the `ssl` object. It should be the one received from `TCP_accept_client`
 *
 * @return 0 on success -1 if an error occurred
 */
int SSL_accept_client(SSL *ssl, Socket sck);

#if defined(__cplusplus)
}
#endif
