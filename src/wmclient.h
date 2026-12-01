/*
 *	Copyright 2026 Carnegie Mellon University. All Rights Reserved.
 *
 *	NO WARRANTY. THIS CARNEGIE MELLON UNIVERSITY AND SOFTWARE ENGINEERING
 *	INSTITUTE MATERIAL IS FURNISHED ON AN "AS-IS" BASIS. CARNEGIE MELLON
 *	UNIVERSITY MAKES NO WARRANTIES OF ANY KIND, EITHER EXPRESSED OR IMPLIED,
 *	AS TO ANY MATTER INCLUDING, BUT NOT LIMITED TO, WARRANTY OF FITNESS FOR
 *	PURPOSE OR MERCHANTABILITY, EXCLUSIVITY, OR RESULTS OBTAINED FROM USE OF
 *	THE MATERIAL. CARNEGIE MELLON UNIVERSITY DOES NOT MAKE ANY WARRANTY OF
 *	ANY KIND WITH RESPECT TO FREEDOM FROM PATENT, TRADEMARK, OR COPYRIGHT
 *	INFRINGEMENT.
 *
 *	Released under a GNU GPL 2.0-style license, please see license.txt or
 *	contact permission@sei.cmu.edu for full terms.
 *
 *	[DISTRIBUTION STATEMENT A] This material has been approved for public
 *	release and unlimited distribution.  Please see Copyright notice for
 *	non-US Government use and distribution. Carnegie Mellon® and CERT® are
 *	registered in the U.S. Patent and Trademark Office by Carnegie Mellon
 *	University.
 *
 *	DM17-0952
 */

/* Client side of the stream transport to wmasterd, shared by welled and gelled.
 *
 * With -t stream a client keeps one connection to wmasterd (vsock STREAM, or
 * TCP with -s) and sends and receives length-prefixed frames on it; see
 * framing.h. wm_send() also covers the datagram transport, so callers do not
 * care which one is in use.
 *
 * The including program must define these globals (welled and gelled do) and
 * print_debug().
 */
#ifndef WMCLIENT_H
#define WMCLIENT_H

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include "vmci_sockets.h"
#else
#include <netinet/in.h>
#include <linux/vm_sockets.h>
#endif

/** use a stream transport instead of datagrams */
extern int stream;
/** address family: AF_VSOCK or AF_INET */
extern int af;
/** vsock (1) or IPv4 (0) */
extern int vsock;
/** FD for wmasterd send; the connection itself with the stream transport */
extern int sockfd;
/** FD for wmasterd receive; the same connection with the stream transport */
extern int myservfd;
extern struct sockaddr_vm servaddr_vm;
extern struct sockaddr_in servaddr_in;

int wm_connect(void);
int wm_send(const void *msg, int len);
int wm_recv(char *buf, int cap);

#endif
