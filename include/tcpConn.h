#pragma once

/*
Thanks to -> https://www.linuxhowtos.org/C_C++/socket.htm
*/
#if defined(__cplusplus)
extern "C" { // Prevents name mangling of functions
#endif

#include <sys/types.h>
// man SOCKET(3P)
//        Upon successful completion, socket() shall return a non-negative integer, the socket file descriptor.  Otherwise, a value of -1 shall be returned and errno set to indicate the error.
// so -1 is an invalid socket
#define INVALID_SOCKET -1

#define DEFAULT_BUFLEN    8192
#define MAX_RECEIVED_SIZE 1073741824 // 2^30 -> 1GiB
typedef int Socket;

/**
 * setup a server listening on the given port with the requested IPv protocol
 *
 * @param[in] port the tcp port to listen to
 * @param[in] IPv the IP protocol version, either numerical 4 or numerical 6
 *
 * @return the constructed server socket
 */
Socket TCP_initialize_server(const unsigned short port, const char IPv);

/**
 * shorthand to close and shutdown a socket
 *
 * @param[in] sck the socket to terminate
 */
void TCP_terminate(const Socket sck);

/**
 * close the given socket, close the related fd
 *
 * @param[in] sck the socket to close
 */
void TCP_close_socket(const Socket sck);

/**
 * send the tcp shutdown message through the socket
 *
 * @param[in] sck the socket to shutdown
 */
void TCP_shutdown_socket(const Socket sck);

/**
 * Appends the received data form `sck` to the end of the given buff, and reallocates is if necessary
 *
 * Whether the client has finished sending a message depends on the higher level protocol, as such this functions reads as much data as it can from `sck` and then adds to `stored_size` the amount of bytes received
 * If the data was not complete this same function can be called again specifying the amount of bytes previously received in `stored_size`, (and thus already present in `buff`) to try to receive more data.
 *
 * buff should be freed by the user after it has been used, unless -2 is returned and the value passed to `buff` is `nullptr` or `NULL`. In that case the buffer was created internally and freed internally and its now `nullptr`
 *
 * Since data is read in chunks if the client sends more than 'MAX_RECEIVED_SIZE` Bytes of data the actual amount stored can be higher, nevertheless it is still stored in the `stored_size` parameter 
 *
 * @param[in] sck the socket created by `TCP_accept_client` to received data from
 * @param[in out] stored_size the number of bytes that were already received and present the buff, after the call it contained the new number of bytes received from the client
 * @param[in out] buff the address where the pointer to the data will be stored
 *
 * @return the number of bytes received in this call, -4 if the client sent more than `MAX_RECEIVED_SIZE` Bytes, -3 if the client shutdown the connection, -2 if an allocation error occurred, -1 if an unrecoverable error occurred
 */
ssize_t TCP_receive_segment(const Socket sck, ssize_t *stored_size, char **buff);

/**
 * Send a segment through specified socket
 *
 * In the case the os's send buffer is full it polls the socket for 2.5 seconds. If the timeout expires it gives up and returns the number of bytes sent until the error
 *
 * If the number of bytes returned is not negative and differs from the amount specified by `size` a timeout occurred
 *
 * @param[in] sck the socket to send data to
 * @param[in] buff the data to send
 * @param[in] size the amount of bytes to send
 *
 * @return the amount of bytes sent, -1 for an unrecoverable error
 */
ssize_t TCP_send_segment(const Socket sck, const char *buff, const size_t size);

/**
 * Accept the connection request from a client and returns the client fd if one is present
 *
 * In the case the opend file limit has been reached this function will continue to return the same error until other file descriptors have been closed
 *
 * @param[in] ssck server socket to accept client from
 *
 * @return a client that wants to connect to this server, -2 if the limit for open files has been reached, -1 if no client is trying to connect or the accept failed
 */
Socket TCP_accept_client(const Socket ssck);

#if defined(__cplusplus)
}
#endif
