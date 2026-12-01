/*
 *	Copyright 2018 Carnegie Mellon University. All Rights Reserved.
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
 *	This Software includes and/or makes use of the following Third-Party
 *	Software subject to its own license:
 *	1. wmediumd (https://github.com/bcopeland/wmediumd)
 *		Copyright 2011 cozybit Inc..
 *	2. mac80211_hwsim (https://github.com/torvalds/linux/blob/master/drivers/net/wireless/mac80211_hwsim.c)
 *		Copyright 2008 Jouni Malinen <j@w1.fi>
 *		Copyright (c) 2011, Javier Lopez <jlopex@gmail.com>
 *
 *	DM17-0952
 */

#define _USE_MATH_DEFINES
#include <stdlib.h>
#include <stdio.h>
#include <getopt.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include <pthread.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#ifdef _WIN32
  #ifndef _WIN32_WINNT
    #define _WIN32_WINNT 0x0501  /* Windows XP. */
  #endif
  /* Winsock's select() takes at most FD_SETSIZE (64) sockets unless raised */
  #ifndef FD_SETSIZE
    #define FD_SETSIZE 1024
  #endif
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include "vmci_sockets.h"
  #include "windows_error.h"
  SERVICE_STATUS g_ServiceStatus = {0};
  SERVICE_STATUS_HANDLE g_StatusHandle = NULL;
  HANDLE g_ServiceStopEvent = INVALID_HANDLE_VALUE;
  HANDLE hThread;
  #define SERVICE_NAME  "wmasterd"
  #define sock_error windows_error
#else
  #include <syslog.h>
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <arpa/inet.h>
  #include <sys/types.h>
  #include <sys/wait.h>
  #include <sys/utsname.h>
  #include <net/if.h>
  #include <ifaddrs.h>
  #include <sys/ioctl.h>
  #include <linux/vm_sockets.h>
  #define IOCTL_VMCI_SOCKETS_GET_AF_VALUE    0x7b8
  #define sock_error perror
#endif

#include "hexdump.h"
#include "framing.h"
#include "sockcompat.h"

#ifdef _ESX5
/** ESXi 5.5 and 6.0 do not have 2.24 so we need to link older one */
__asm__(".symver memcpy,memcpy@GLIBC_2.2.5");
#endif
#ifdef _ESX6
__asm__(".symver memcpy,memcpy@GLIBC_2.2.5");
#endif

/*
#ifdef _ESX7
*/
/** When compiling on a system that has glibc of 2.34 or higher, we need
 * to update many symbols and also figure out how to link pthread functions
 * because they are no longer separate.
 * This is not working... maybe try static compilation??
 */
/*
__asm__(".symver __libc_start_main_old,__libc_start_main@GLIBC_2.2.5");
int __libc_start_main_old(int (*main) (int, char **, char **),
			  int argc,
			  char **argv,
			  __typeof (main) init,
			  void (*fini) (void),
			  void (*rtld_fini) (void),
			  void *stack_end);

int __wrap___libc_start_main(int (*main) (int, char **, char **),
			     int argc,
			     char **argv,
			     __typeof (main) init,
			     void (*fini) (void),
			     void (*rtld_fini) (void),
			     void *stack_end)
{
  return __libc_start_main_old(main,argc,argv,init,fini,rtld_fini,stack_end);
}

#endif
*/
/*
__asm__(".symver pthread_create,pthread_create@GLIBC_2.2.5");
__asm__(".symver pthread_join,pthread_join@GLIBC_2.2.5");
__asm__(".symver pthread_cancel,pthread_cancel@GLIBC_2.2.5");
__asm__(".symver pthread_mutex_destroy,pthread_mutex_destroy@GLIBC_2.2.5");
__asm__(".symver pthread_mutex_unlock,pthread_mutex_unlock@GLIBC_2.2.5");
__asm__(".symver pthread_mutex_init,pthread_mutex_init@GLIBC_2.2.5");
__asm__(".symver pthread_mutex_lock,pthread_mutex_lock@GLIBC_2.2.5");
*/

#include "wmasterd.h"

/** whether we are vsock or ip */
int vsock;
/** broadcast address for main interface */
char broadcast_addr[16];
/** interface whose broadcast address is used for the host-to-host relay */
char *relay_interface;
/** explicit destination for the host-to-host relay, instead of a broadcast */
char *relay_address;
/** whether the relay destination is a broadcast address (we hear our own) */
int relay_is_broadcast;
/** Whether to broadcast frames to host subnet */
int broadcast;
/** Port used to receive frames from welled or gelled */
#define WMASTERD_PORT       	1111
/** Port used to send frames to welled */
#define WMASTERD_PORT_WELLED	2222
/** Port used to send frames to gelled */
#define WMASTERD_PORT_GELLED	3333
/** Buffer size for VMCI datagrams */
#define VMCI_BUFF_LEN   10000
/** Buffer size for UDP datagrams */
#define BUFF_LEN	10000
/** Buffer size for VMX config file */
#define LINE_BUF	8192

/** mutex for linked list access */
pthread_mutex_t list_mutex;
/** mutex for cache file access */
pthread_mutex_t file_mutex;
/** thread id for sending nmea */
pthread_t nmea_tid;
/** thread id for receving broadcast frames */
pthread_t hosts_tid;
/** thread id for reading console */
pthread_t console_tid;

/** Whether to print verbose output */
int verbose;
/** Whether to break loop after signal */
int running;
/** Whether we are running on an ESX host */
int esx;
/** Whether to print status on next loop */
int print_status;
/** Whether to check room before transmission */
int check_room;
/** Whether to update room on each frames receipt */
int update_room;
/** Whether to prepand distance to frames */
int send_distance;
/** Whether to send PASHR statements */
int send_pashr;
/** use a stream transport (vsock STREAM or TCP) instead of datagrams */
int stream;
/** Whether to use a cache file for locations */
int cache;
/** Filename for caching locations */
char *cache_filename;
/** file pointer for cache file */
FILE *cache_fp;
/** for the desired log level */
int loglevel;

/** for address family */
int af;
/** socket for sending to welled clients */
int send_sockfd;
/* server socket */
int myservfd;
/** sockaddr_vm for vmci clients */
struct sockaddr_vm servaddr_vm;
/** sockaddr_vm for vmci server */
struct sockaddr_vm myservaddr_vm;
/** sockaddr_in for ip clients */
struct sockaddr_in servaddr_in;
/** sockaddr_in for ip server */
struct sockaddr_in myservaddr_in;
/** for head of linked list */
struct client *head;

#ifdef _WIN32
WSADATA wsa_data;
#endif

/**
 *	@brief Prints the CLI help
 *	@param exval - exit code
 *	@return - void, calls exit()
 */
void show_usage(int exval)
{
	/* allow help2man to read this */
	setbuf(stdout, NULL);

	printf("wmasterd - wireless master daemon\n\n");

 	printf("Usage: wmasterd [-hVvbrudiP] [-p <port>] [-t <transport>] [-I <interface>]\n       [-R <address>] [-D <level>] [-c <file>]\n\n");

	printf("Options:\n");
	printf("  -h, --help			print this help and exit\n");
	printf("  -V, --version			print version and exit\n");
	printf("  -v, --verbose			verbose output\n");
	printf("  -b, --broadcast       relay frames to other wmasterd hosts\n");
	printf("  -I, --interface       interface whose broadcast address -b uses\n");
	printf("  -R, --relay-address   relay to this address instead of a broadcast (implies -b)\n");
	printf("  -r, --no-room-check	do not check room id\n");
	printf("  -u, --update-room     update room on receipt\n");
	printf("  -d, --distance		prepend distance to frames\n");
	printf("  -D, --debug			debug level for syslog\n");
	printf("  -c, --cache			file to save location data\n");
	printf("  -n, --nogps			disable nmea\n");
 	printf("  -i, --ipv4			use ipv4\n");
	printf("  -p, --port			listen port\n");
	printf("  -t, --transport		dgram (default) or stream (vsock STREAM, or TCP with -i)\n");
	printf("  -P, --pashr			send pashr frames\n\n");

	printf("Copyright (C) 2015-2024 Carnegie Mellon University\n\n");
	printf("License GPLv2: GNU GPL version 2 <http://gnu.org/licenses/gpl.html>\n");
	printf("This is free software; you are free to change and redistribute it.\n");
	printf("There is NO WARRANTY, to the extent permitted by law.\n\n");

	printf("Report bugs to <arwelle@cert.org>\n\n");

	exit(exval);
}

void print_debug(int level, char *format, ...)
{
	char buffer[1024];

	if (loglevel < 0) {
		return;
	}
	if (level > loglevel) {
		return;
	}

	va_list args;
	va_start(args, format);
	/* vsprintf() into a fixed buffer overflows on a long message */
	vsnprintf(buffer, sizeof(buffer), format, args);
	va_end(args);

	char *lev;
	switch(level) {
		case 0:
			lev = "emerg";
			break;
		case 1:
			lev = "alert";
			break;
		case 2:
			lev = "crit";
			break;
		case 3:
			lev = "error";
			break;
		case 4:
			lev = "warning";
			break;
		case 5:
			lev = "notice";
			break;
		case 6:
			lev = "info";
			break;
		case 7:
			lev = "debug";
			break;
		default:
			lev = "unknown";
			break;
	}

#ifndef _WIN32
	syslog(level, "%s: %s", lev, buffer);
#else
	time_t now;
	struct tm *mytime;
	char timebuff[128];
	time(&now);
	mytime = gmtime(&now);

	if (strftime(timebuff, sizeof(timebuff), "%Y-%m-%dT%H:%M:%SZ", mytime)) {
		printf("%s - wmasterd: %8s: %s\n", timebuff, lev, buffer);
	} else {
		printf("wmasterd: %8s: %s\n", lev, buffer);
	}
#endif
}

/**
 *	Copy a string that may not be NUL-terminated into a buffer of size bytes,
 *	always NUL-terminating the result (strncpy does not)
 */
static void copy_str(char *dest, const char *src, size_t size)
{
	size_t n = strnlen(src, size - 1);

	memcpy(dest, src, n);
	dest[n] = '\0';
}

/**
 *	Copy the part of a text line after "skip" leading bytes and before "trim"
 *	trailing bytes (the quotes and newline of a .vmx value) into a buffer of
 *	size bytes, truncating if needed, and always NUL-terminate
 */
static void copy_field(char *dest, size_t size, const char *line,
		size_t line_len, size_t skip, size_t trim)
{
	size_t n = 0;

	if (line_len > skip + trim)
		n = line_len - skip - trim;
	if (n > size - 1)
		n = size - 1;
	memcpy(dest, line + skip, n);
	dest[n] = '\0';
}

/**
 *      convert radians to degrees
 *      @param rad - angle in radians
 *      @return degrees
 */
double radians_to_degrees(double rad) {
	return (rad * 180 / M_PI);
}

/**
 *      convert degrees to radians
 *      @param deg - angle in degrees
 *      @return radians
 */
double degrees_to_radians(double deg) {
	return (deg * M_PI / 180);
}

/**
 *	Convert decimal degrees to decimal minutes
 *
 */
void dec_deg_to_dec_min(float orig, char *dest, int len)
{
	int deg;
	float min;
	char ch;
	char *temp = NULL;

	deg = (int)orig;
	min = (orig - deg) * 60;

	switch (len) {
	// lat
	case 12:
		temp = calloc(len + 1, 1);
		if (orig < 0) {  /* not deg: (int)-0.5 == 0 lost the sign */
			ch = 'S';
		} else {
			ch = 'N';
		}
		if (min < 0)
			min *= -1;
		if (snprintf(temp, len, "%02d%07.4f,%c",
				abs(deg), min, ch) >= len)
			print_debug(LOG_ERR, "latitude truncated");
		strncpy(dest, temp, len);
		break;
	// lon
	case 13:
		temp = calloc(len + 1, 1);
		if (orig < 0) {  /* not deg: (int)-0.5 == 0 lost the sign */
			ch = 'W';
		} else {
			ch = 'E';
		}
		if (min < 0)
			min *= -1;
		if (snprintf(temp, len, "%03d%07.4f,%c",
				abs(deg), min, ch) >= len)
			print_debug(LOG_ERR, "longitude truncated");
		strncpy(dest, temp, len);
		break;
	}
	free(temp);
	return;
}

/**
 *
 */
void update_cache_file_info(struct client *node)
{
	print_debug(LOG_DEBUG, "update_cache_file_info");

	char buf[1024];
	unsigned int address;
	int ret;
	long pos;
	int matched;
	struct in_addr ip;
	char ip_address[16];
	int radio_id;
	struct in_addr ipmatch = { 0 };

	if (node == NULL)
		return;

	if (!cache)
		return;

	address = node->address;
	ip.s_addr = node->address;

	pthread_mutex_lock(&file_mutex);

	fseek(cache_fp, 0, SEEK_SET);
	pos = 0;
	matched = 0;

	while ((fgets(buf, 1024, cache_fp)) != NULL) {
		if (vsock) {
			ret = sscanf(buf, "%u %d", &address, &radio_id);
		} else {
			ret = sscanf(buf, "%15s %d", ip_address, &radio_id);
			inet_pton(AF_INET, ip_address, &ipmatch);
		}
		// TODO handle ip.. should this not look for 2?
		if (ret != 2) {
			remove_newline(buf);
			print_debug(LOG_ERR, "did not parseline for '%s'", buf);
		} else if (!vsock && (ip.s_addr == ipmatch.s_addr) && (radio_id == node->radio_id)) {
			matched = 1;
			break;
		} else if (vsock && (address == node->address) && (radio_id == node->radio_id)) {
			matched = 1;
			break;
		}
		if (verbose) {
			printf("'%s'\n", buf);
		}
		pos = ftell(cache_fp);
	}
	/* end of file reached */
	char *format_ipv4 = "%-16s %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
	char *format_vsock = "%-16u %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";

	/* check for match */
	if (matched) {
		fseek(cache_fp, pos, SEEK_SET);

		if (vsock) {
			fprintf(cache_fp,
				format_vsock,
				node->address, node->radio_id, node->room,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude,
				node->loc.velocity,
				node->loc.heading,
				node->loc.pitch,
				node->name);
		} else {
			fprintf(cache_fp,
				format_ipv4,
				inet_ntoa(ip), node->radio_id, node->room,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude,
				node->loc.velocity,
				node->loc.heading,
				node->loc.pitch,
				node->name);
		}
		fflush(cache_fp);
	} else {
		if (vsock) {
			print_debug(LOG_ERR, "no match for node %d radio %d in cache file", node->address, node->radio_id);
		} else {
			print_debug(LOG_ERR, "no match for node %s radio %d in cache file", inet_ntoa(ip), node->radio_id);
		}
	}

	pthread_mutex_unlock(&file_mutex);
}

/**
 *  remove newline from a line of text to print better on console
 *  @param str - string to be modified
*/
void remove_newline(char *str)
{
	size_t len = strnlen(str, 1024);

	/* str[len - 1] on an empty string reads before the buffer */
	if (len > 0 && str[len - 1] == '\n')
		str[len - 1] = '\0';
}

/**
 *	update the cache file which stores location data
 */
void update_cache_file_location(struct client *node)
{
	print_debug(LOG_DEBUG, "update_cache_file_location");

	char buf[1024];
	unsigned int address;
	int ret;
	long pos;
	int matched;
	char ip_address[16];
	struct in_addr ip;
	int radio_id;
	struct in_addr ipmatch = { 0 };

	if (node == NULL)
		return;

	if (!cache)
		return;

	address = node->address;
	ip.s_addr = node->address;

	pthread_mutex_lock(&file_mutex);

	fseek(cache_fp, 0, SEEK_SET);
	pos = 0;
	matched = 0;

	while ((fgets(buf, 1024, cache_fp)) != NULL) {
		if (vsock) {
			ret = sscanf(buf, "%u %d", &address, &radio_id);
		} else {
			ret = sscanf(buf, "%15s %d", ip_address, &radio_id);
			inet_pton(AF_INET, ip_address, &ipmatch);
		}
		if (ret != 2) {
			remove_newline(buf);
			print_debug(LOG_ERR, "did not parseline for '%s'", buf);
		} else if (!vsock && (ip.s_addr == ipmatch.s_addr) && (radio_id == node->radio_id)) {
			matched = 1;
			break;
		} else if (vsock && (address == node->address)) {
			matched = 1;
			break;
		}
		if (verbose) {
			printf("'%s'\n", buf);
		}
		pos = ftell(cache_fp);
	}
	/* wmasterd: end of file reached */
	char *format_ipv4 = "%-16s %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
	char *format_vsock = "%-16u %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";

	/* check for match */
	if (matched) {
		fseek(cache_fp, pos, SEEK_SET);

		if (vsock) {
			fprintf(cache_fp,
				format_vsock,
				node->address, node->radio_id, node->room,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude, node->loc.velocity,
				node->loc.heading, node->loc.pitch,
				node->name);
		} else {
			fprintf(cache_fp,
				format_ipv4,
				inet_ntoa(ip), node->radio_id, node->room,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude, node->loc.velocity,
				node->loc.heading, node->loc.pitch,
				node->name);
		}
		fflush(cache_fp);
	} else {
		if (vsock) {
			print_debug(LOG_ERR, "no match for node %d radio %d in cache file", node->address, node->radio_id);
		} else {
			print_debug(LOG_ERR, "no match for node %s radio %d in cache file", inet_ntoa(ip), node->radio_id);
		}
	}

	pthread_mutex_unlock(&file_mutex);
}

/**
 *	find and update follows of this vm by name
 */
void update_followers(struct client *node)
{
	struct client *curr;

	if (node == NULL)
		return;

	curr = head;

	while (curr != NULL) {
		/* name is 1024 in header file - caution */
		if ((strnlen(curr->loc.follow, FOLLOW_LEN) > 0) &&
				(strncmp(curr->loc.follow, node->name,
					FOLLOW_LEN - 1) == 0)) {
			curr->loc.latitude = node->loc.latitude;
			curr->loc.longitude = node->loc.longitude;
			curr->loc.altitude = node->loc.altitude;
			curr->loc.velocity = node->loc.velocity;
			curr->loc.heading = node->loc.heading;
			strncpy(curr->loc.nmea_zda,
				node->loc.nmea_zda, NMEA_LEN);
			strncpy(curr->loc.nmea_gga, node->loc.nmea_gga,
				NMEA_LEN);
			strncpy(curr->loc.nmea_rmc, node->loc.nmea_rmc,
				NMEA_LEN);
			if (send_pashr) {
				strncpy(curr->loc.nmea_pashr, node->loc.nmea_rmc,
					NMEA_LEN);
			}
			update_cache_file_location(curr);
			print_debug(LOG_NOTICE, "follower %s synced to master %s",
					curr->name, curr->loc.follow);
		}
		curr = curr->next;
	}
	return;
}

/**
 *	Updates the location of a node
 *	should be called when i get a new set of coordinates
 *	or a new nmea sentence from the gelled udp socket
 *	which is not yet implemented
 */
void update_node_location(struct client *node, struct update_2 *data)
{
	/*
	 * use velocity to update coordinates
	 * loc struct may not need to passed if just using velocity
	 * velocity: 1 knot = 1.15078 mph
	 * this is not that simple because i need to convert the
	 * format of the lat and long from degrees....
	 * lat and lon are relative angular position from
	 * equator and prime meridian
	 * 1 degree = 69 miles
	 * 1 minute = 6072 feet
	 * 1 second = 101.2 feet
	 * gps uses degrees/decimal minutes system with minutes dvided
	 * by decimal instead of using seconds with are 1/60 of a minute
	 */

	double r;
	double dy;
	double dx;
	double dv;
	float angle;
	float ms;
	float overage;
	struct in_addr ip;
	ip.s_addr = node->address;

	/* radius of earth in meters */
	r = 6378137;

	/* a passed location means update data */
	if (data) {
		print_debug(LOG_DEBUG, "processing update");

		/* check for follow and set in node */
		if (strnlen(data->follow, FOLLOW_LEN) > 0) {
			print_debug(LOG_DEBUG, "follow exists in update");
			if (strncmp(data->follow, "CLEAR", 5) == 0) {
				if (vsock) {
					print_debug(LOG_NOTICE, "clearing follow on %u radio%d",
							node->address, node->radio_id);
				} else {
					print_debug(LOG_NOTICE, "clearing follow on %s radio %d",
							inet_ntoa(ip), node->radio_id);
				}
				memset(node->loc.follow, 0, FOLLOW_LEN);
			} else {
				copy_str(node->loc.follow,
						data->follow, FOLLOW_LEN);
				if (vsock) {
					print_debug(LOG_NOTICE, "set follow to %s on %u radio %d",
							node->loc.follow, node->address, node->radio_id);
				} else {
					print_debug(LOG_NOTICE, "set follow to %s on %s radio %d",
							node->loc.follow, inet_ntoa(ip), node->radio_id);
				}
			}
		}

		if (strnlen(node->loc.follow, FOLLOW_LEN) > 0) {
			print_debug(LOG_DEBUG, "we need to update a master instead of this node");
			struct client *master = get_node_by_name(node->loc.follow);
			//node = get_node_by_name(node->loc.follow);

			/*
			 * TODO: check windows
			 * it will fail name check unless set
			 */

			if (!master) {
				if (vsock) {
					print_debug(LOG_INFO, "no master for follow on %u radio %d",
							node->address, node->radio_id);
				} else {
					print_debug(LOG_INFO, "no master for follow on %s radio %d",
							inet_ntoa(ip), node->radio_id);
				}
			} else {
				print_debug(LOG_INFO, "node set to follow %s", node->loc.follow);
				print_debug(LOG_DEBUG, "update master instead");
				node = master;
			}
		} else {
			print_debug(LOG_DEBUG, "no follow set");
		}

		if (verbose) {
			printf("old position: %.8f %.8f\n",
					node->loc.latitude, node->loc.longitude);
			printf("old heading:  %f\n", node->loc.heading);
			printf("old velocity: %f\n", node->loc.velocity);
			printf("old altitude: %f\n", node->loc.altitude);
			printf("old pitch:    %f\n", node->loc.pitch);
		}

		/* update velocity */
		if (data->velocity != -1)
			node->loc.velocity = data->velocity;

		/* update heading */
		if (data->heading != -1)
			node->loc.heading = data->heading;

		/* update pitch angle */
		if (data->pitch != -1)
			node->loc.pitch = data->pitch;

		/* update coordinates */
		if ((data->latitude >= -90) &&
				(data->latitude <= 90))
			node->loc.latitude = data->latitude;
		if ((data->longitude >= -180) &&
				(data->longitude <= 180))
			node->loc.longitude = data->longitude;

		/* update altitude */
		if (data->altitude != -1)
			node->loc.altitude = data->altitude;

		/* correct bad values */
		if (isnan(node->loc.heading)) {
			node->loc.heading = 0;
		}
		if (isnan(node->loc.velocity)) {
			node->loc.velocity = 0;
		}
		if (isnan(node->loc.altitude)) {
			node->loc.altitude = 0;
		}
		if (isnan(node->loc.pitch)) {
			node->loc.pitch = 0;
		}

		int age = time(NULL) - node->time;

		if (vsock) {
			print_debug(LOG_NOTICE,
					"%-16u %-5d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s",
					node->address, node->radio_id, node->room, age,
					node->loc.latitude, node->loc.longitude,
					node->loc.altitude, node->loc.velocity,
					node->loc.heading, node->loc.pitch,
					node->name);
		} else {
			print_debug(LOG_NOTICE,
					"%-16s %-5d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s",
					inet_ntoa(ip), node->radio_id, node->room, age,
					node->loc.latitude, node->loc.longitude,
					node->loc.altitude, node->loc.velocity,
					node->loc.heading, node->loc.pitch,
					node->name);
		}

		update_cache_file_location(node);
		update_followers(node);

		print_debug(LOG_DEBUG, "updates from data complete");
		return;
	}

	/* followers get updated after master node, skip it here */
	if (strnlen(node->loc.follow, FOLLOW_LEN) > 0) {
		print_debug(LOG_DEBUG, "skipping update of follower %s",
				node->name);
		return;
	}

	/* do not update location if device is not moving */
	if (node->loc.velocity == 0) {
		print_debug(LOG_DEBUG, "skipping update with no velocity %s",
				node->name);
		return;
	}

	/* correct bad values */
	if (isnan(node->loc.heading)) {
		node->loc.heading = 0;
	}
	if (isnan(node->loc.velocity)) {
		node->loc.velocity = 0;
	}
	if (isnan(node->loc.altitude)) {
		node->loc.altitude = 0;
	}
	if (isnan(node->loc.pitch)) {
		node->loc.pitch = 0;
	}

	/* move location */
	angle = node->loc.heading;

	/* meters per second */
	ms = (node->loc.velocity * 1852 / 3600);

	/* convert degrees to radians */
	angle *= M_PI / 180;

	dy = ms * cosf(angle);
	dx = ms * sinf(angle);

	node->loc.latitude += (dy / r) * (180 / M_PI);
	node->loc.longitude += (dx / r) * (180 / M_PI) /
		cosf(node->loc.latitude * (M_PI / 180));

	/* adjust heading, lat and lon as we cross north pole */
	if (node->loc.latitude > 90) {
		/* printf("wmasterd: crossing north pole\n"); */
		overage = node->loc.latitude - 90;
		node->loc.latitude = 90 - overage;
		if (node->loc.heading < 90)
			node->loc.heading += 180;
		else if (node->loc.heading > 270)
			node->loc.heading -= 180;
		if (node->loc.longitude < 0)
			node->loc.longitude += 180;
		else
			node->loc.longitude -= 180;
	}

	/* adjust heading, lat and lon as we cross south pole */
	if (node->loc.latitude < -90) {
		/* printf("wmasterd: crossing south pole\n"); */
		overage = node->loc.latitude + 90;
		node->loc.latitude = -90 - overage;
		if (node->loc.heading > 90)
			node->loc.heading += 180;
		else if (node->loc.heading < 270)
			node->loc.heading -= 180;
		if (node->loc.longitude < 0)
			node->loc.longitude += 180;
		else
			node->loc.longitude -= 180;
	}

	/* adjust longitude as we cross east to west */
	if (node->loc.longitude > 180) {
		/* printf("wmasterd: crossing prime meridian\n"); */
		node->loc.longitude -= 360;
	}
	/* adjust longitude as we cross west to east */
	if (node->loc.longitude < -180) {
		/* printf("wmasterd: crossing dateline\n"); */
		node->loc.longitude += 360;
	}

	/* keep heading less than 360 */
	if (node->loc.heading >= 360)
		node->loc.heading -= 360;

	/* update altitude */
	if (node->loc.pitch) {
		angle = node->loc.pitch;
		angle *= M_PI / 180;
		dv = ms * sinf(angle);
		node->loc.altitude += dv;
	}

	int age = time(NULL) - node->time;
	if (vsock) {
		print_debug(LOG_NOTICE,
				"%-16u %-5d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s",
				node->address, node->radio_id, node->room, age,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude, node->loc.velocity,
				node->loc.heading, node->loc.pitch,
				node->name);
	} else {
		print_debug(LOG_NOTICE,
				"%-16s %-5d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s",
				inet_ntoa(ip), node->radio_id, node->room, age,
				node->loc.latitude, node->loc.longitude,
				node->loc.altitude, node->loc.velocity,
				node->loc.heading, node->loc.pitch,
				node->name);
	}

	update_cache_file_location(node);
	update_followers(node);

	return;
}

/**
 *	This function calcluates an NMEA checksum value
 *	@param input - nmea sentence
 *	@return - checksum
 */
unsigned int nmea_checksum(char *input)
{
	char c;
	unsigned int checksum;
	int len;
	int i;

	checksum = 0;
	len = strlen(input);

	for (i = 0; i < len; i++) {
		c = input[i];
		checksum = checksum ^ c;
	}

	return checksum;
}

/**
 *	Creates an NMEA sentence based on a struct location
 *	@param node - struct client for node
 *	@return - pointer to new NMEA sentence
 */
void create_new_sentences(struct client *node)
{
	time_t now;
	struct tm *tmp;
	char timestamp[10];
	char date[11];
	char rmc_date[7];
	char temp[NMEA_LEN];
	unsigned int checksum;
	char lat[12];
	char lon[13];

	memset(node->loc.nmea_zda, 0, NMEA_LEN);
	memset(node->loc.nmea_gga, 0, NMEA_LEN);
	memset(node->loc.nmea_rmc, 0, NMEA_LEN);
	memset(node->loc.nmea_pashr, 0, NMEA_LEN);

/*
	memset(node->loc.nmea_gsa, 0, NMEA_LEN);
	memset(node->loc.nmea_gsv1, 0, NMEA_LEN);
	memset(node->loc.nmea_gsv2, 0, NMEA_LEN);
	memset(node->loc.nmea_gsv3, 0, NMEA_LEN);
*/

	/* we need the current time  to format sentences */
	now = time(NULL);
	tmp = localtime(&now);

	if (tmp == NULL) {
		perror("wmasterd: localtime");
	} else {
		strftime(timestamp, 10, "%H%M%S.00", tmp);
		strftime(date, 11, "%d,%m,%Y", tmp);
		strftime(rmc_date, 7, "%d%m%y", tmp);
	}

	update_node_location(node, NULL);

/*
$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47
Where:
     GGA	  Global Positioning System Fix Data
     123519       Fix taken at 12:35:19 UTC
     4807.038,N   Latitude 48 deg 07.038' N
     01131.000,E  Longitude 11 deg 31.000' E
     1	    Fix quality: 0 = invalid
			       1 = GPS fix (SPS)
			       2 = DGPS fix
			       3 = PPS fix
			       4 = Real Time Kinematic
			       5 = Float RTK
			       6 = estimated (dead reckoning) (2.3 feature)
			       7 = Manual input mode
			       8 = Simulation mode
     08	   Number of satellites being tracked
     0.9	  Horizontal dilution of position
     545.4,M      Altitude, Meters, above mean sea level
     46.9,M       Height of geoid (mean sea level) above WGS84
		      ellipsoid
     (empty field) time in seconds since last DGPS update
     (empty field) DGPS station ID number
     *47	  the checksum data, always begins with *


  $GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1*39

Where:
     GSA      Satellite status
     A	Auto selection of 2D or 3D fix (M = manual)
     3	3D fix - values include: 1 = no fix
				       2 = 2D fix
				       3 = 3D fix
     04,05... PRNs of satellites used for fix (space for 12)
     2.5      PDOP (dilution of precision)
     1.3      Horizontal dilution of precision (HDOP)
     2.1      Vertical dilution of precision (VDOP)
     *39      the checksum data, always begins with *

  $GPGSV,2,1,08,01,40,083,46,02,17,308,41,12,07,344,39,14,22,228,45*75

Where:
      GSV	  Satellites in view
      2	    Number of sentences for full data
      1	    sentence 1 of 2
      08	   Number of satellites in view

      01	   Satellite PRN number
      40	   Elevation, degrees
      083	  Azimuth, degrees
      46	   SNR - higher is better
	   for up to 4 satellites per sentence
      *75	  the checksum data, always begins with *


$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A

Where:
     RMC	  Recommended Minimum sentence C
     123519       Fix taken at 12:35:19 UTC
     A	    Status A=active or V=Void.
     4807.038,N   Latitude 48 deg 07.038' N
     01131.000,E  Longitude 11 deg 31.000' E
     022.4	Speed over the ground in knots
     084.4	Track angle in degrees True
     230394       Date - 23rd of March 1994
     003.1,W      Magnetic Variation
     *6A	  The checksum data, always begins with *

  $GPZDA,hhmmss.ss,dd,mm,yyyy,xx,yy*CC
  $GPZDA,201530.00,04,07,2002,00,00*60

where:
	hhmmss    HrMinSec(UTC)
	dd,mm,yyy Day,Month,Year
	xx	local zone hours -13..13
	yy	local zone minutes 0..59
	*CC       checksum

PASHR
	https://docs.novatel.com/OEM7/Content/SPAN_Logs/PASHR.htm
$PASHR,123816.80,312.95,T, -0.83,-0.42, -0.01,0.234,0.224,0.298,2,1*0B
$PASHR,135920.00,  0.00,T,000.00, 0.00,000.00,0.000,0.000,0.000,0,0*2C

where
$PASHR Proprietary Heading, Roll, Pitch and Heave
HHMMSS.SSS UTC Time encoded as HH (hours, 24 hour format), MM (minutes) and SS.SSS
(seconds with 3 decimal places). This field will be blank until UTC time is
known. GPS time may be known before UTC time is known.
HHH.HH True Heading of the navigation system, from 0 to 359.99 degrees, using 2
decimal places.
T The character ‘T’ is output by the navigation system to represent that the
heading is to true north. Grid north and magnetic north are not output.
RRR.RR Roll of the navigation system, measured in degrees, with leading sign, leading
0’s where needed and 2 decimal places. Positive values mean that the left side
is up.
PPP.PP Pitch of the navigation system, measured in degrees, with leading sign, leading
0’s where needed and 2 decimal places. Positive values mean that the front is
up.
aaa.aa Heave of the navigation system, measured in metres, with leading sign, leading
0’s where needed and 2 decimal places. This is not output by the navigation
system.
r.rrr Roll accuracy in degrees and with 3 decimal places.
p.ppp Pitch accuracy in degrees and with 3 decimal places.
h.hhh Heading accuracy in degrees and with 3 decimal places.
Q1 GPS Position mode.
0 – No GPS position fix
1 – All GPS position fixes apart from “2”
2 – RTK Integer position fix
Q2 IMU Status
0 – IMU is OK
1 – IMU error
*CS Checksum separator and checksum

*/
/*
	snprintf(node->loc.nmea_gsa, NMEA_LEN, "$GPGSA,M,3,21,18,15,24,10,14,27,13,46,,,,1.7,1.0,1.4*35");
	snprintf(node->loc.nmea_gsv1, NMEA_LEN, "$GPGSV,3,1,12,21,70,221,41,18,67,322,44,15,52,050,24,24,49,124,30*7C");
	snprintf(node->loc.nmea_gsv2, NMEA_LEN, "$GPGSV,3,2,12,10,34,297,36,14,17,234,35,27,15,301,33,13,14,049,16*7A");
	snprintf(node->loc.nmea_gsv3, NMEA_LEN, "$GPGSV,3,3,12,46,36,205,37,20,39,094,11,32,64,043,39,04,67,247,*71");
*/

	dec_deg_to_dec_min(node->loc.latitude, lat, 12);
	dec_deg_to_dec_min(node->loc.longitude, lon, 13);

	/* ZDA */
	memset(temp, 0, NMEA_LEN);
	snprintf(temp, NMEA_LEN, "GPZDA,%s,%s,-05,00", timestamp, date);
	checksum = nmea_checksum(temp);
	if (snprintf(node->loc.nmea_zda, NMEA_LEN, "$%s*%02X", temp, checksum) >= NMEA_LEN)
		print_debug(LOG_ERR, "ZDA sentence truncated");

	/* RMC */
	memset(temp, 0, NMEA_LEN);
	snprintf(temp, NMEA_LEN, "GPRMC,%s,A,%s,%s,%.2f,%.2f,%s,,,D", timestamp, lat, lon, node->loc.velocity, node->loc.heading, rmc_date);
	checksum = nmea_checksum(temp);
	if (snprintf(node->loc.nmea_rmc, NMEA_LEN, "$%s*%02X", temp, checksum) >= NMEA_LEN)
		print_debug(LOG_ERR, "RMC sentence truncated");

	/* GGA */
	memset(temp, 0, NMEA_LEN);
	snprintf(temp, NMEA_LEN, "GPGGA,%s,%s,%s,2,09,1.0,%05.2f,M,0,M,0,0", timestamp, lat, lon, node->loc.altitude);
	checksum = nmea_checksum(temp);
	if (snprintf(node->loc.nmea_gga, NMEA_LEN, "$%s*%02X", temp, checksum) >= NMEA_LEN)
		print_debug(LOG_ERR, "GGA sentence truncated");

	if (send_pashr) {
		/* PASHR */
		memset(temp, 0, NMEA_LEN);
		snprintf(temp, NMEA_LEN, "PASHR,%s,%.2f,T,000.00,%03.2f,000.00,0.000,0.000,0.000,0,0", timestamp, node->loc.heading, node->loc.pitch);
		checksum = nmea_checksum(temp);
		if (snprintf(node->loc.nmea_pashr, NMEA_LEN, "$%s*%02X", temp, checksum) >= NMEA_LEN)
			print_debug(LOG_ERR, "PASHR sentence truncated");
	}

	return;
}

/**
 *	Thread for NMEA sentence generation and transmission
 */
void *produce_nmea(void *arg)
{
	while (running) {
		send_nmea_to_nodes();
		sleep(1);
	}
	return ((void *)0);
}

/**
 *	Thread for console read
 *  will print status when user enters 'p'
 */
void *read_console(void *arg)
{
	print_debug(LOG_DEBUG, "starting console thread");
	while (running) {
		/* read console; stop on EOF (stdin is /dev/null under systemd) */
		int ch = getchar();
		if (ch == EOF)
			break;
		if (ch == 'p')
			print_status = 1;
	}
	return ((void *)0);
}

static void process_welled_message(char *buf, int bytes, unsigned int src_addr, int fd);

/* --- Stream transport (-t stream) --- */

/** most simultaneous welled/gelled connections */
#define MAX_CONNS	256

/** one accepted connection from a welled or gelled */
struct conn {
	int fd;				/* -1 when the slot is free */
	struct frame_reader reader;
};

static struct conn conns[MAX_CONNS];

static void conns_init(void)
{
	int i;

	for (i = 0; i < MAX_CONNS; i++)
		conns[i].fd = -1;
}

static struct conn *conn_by_fd(int fd)
{
	int i;

	for (i = 0; i < MAX_CONNS; i++) {
		if (conns[i].fd == fd)
			return &conns[i];
	}
	return NULL;
}

/**
 *	close a connection and forget it in every node (the nodes stay until
 *	the caller or the inactivity timer removes them)
 */
static void conn_close(struct conn *c)
{
	struct client *n;

	for (n = head; n != NULL; n = n->next) {
		if (n->welled_fd == c->fd)
			n->welled_fd = -1;
		if (n->gelled_fd == c->fd)
			n->gelled_fd = -1;
	}
	print_debug(LOG_INFO, "closed connection fd %d", c->fd);
	sock_close(c->fd);
	frame_reader_free(&c->reader);
	c->fd = -1;
}

/** accept a new welled/gelled connection */
static void stream_accept(void)
{
	struct sockaddr_storage ss;
	socklen_t sl = sizeof(ss);
	int fd;
	int i;

	fd = accept(myservfd, (struct sockaddr *)&ss, &sl);
	if (fd < 0) {
		print_debug(LOG_ERR, "accept failed");
		return;
	}
#ifndef _WIN32
	/* a descriptor above FD_SETSIZE cannot go in an fd_set (Winsock counts sockets instead) */
	if (fd >= FD_SETSIZE) {
		print_debug(LOG_ERR, "too many open files, refusing connection");
		close(fd);
		return;
	}
#endif
	for (i = 0; i < MAX_CONNS && conns[i].fd >= 0; i++)
		;
	if (i == MAX_CONNS) {
		print_debug(LOG_ERR, "too many connections, refusing connection");
		sock_close(fd);
		return;
	}
	/* a peer that stops reading must not stall every other node for long */
	sock_set_timeout(fd, SO_SNDTIMEO, 1);
	if (!vsock) {
		/* small frames must not wait for Nagle's algorithm (tens of ms) */
		sock_set_int(fd, IPPROTO_TCP, TCP_NODELAY, 1);
		/* notice a peer that vanished without closing (power cut, dead path) */
		sock_set_keepalive(fd, 10, 10);
	}
	conns[i].fd = fd;
	frame_reader_init(&conns[i].reader);
	print_debug(LOG_INFO, "accepted connection fd %d", fd);
}

/** read from a connection and handle every complete message */
static void stream_read(struct conn *c)
{
	char chunk[BUFF_LEN];
	char msg[BUFF_LEN];
	ssize_t n;
	unsigned int src_addr = 0;
	struct sockaddr_storage ss;
	socklen_t sl = sizeof(ss);
	const unsigned char *payload;
	int len;

	n = recv(c->fd, chunk, sizeof(chunk), 0);
	if (n < 0 && (sock_interrupted() || sock_would_block()))
		return;
	if (n <= 0 || frame_reader_feed(&c->reader, chunk, n) < 0) {
		conn_close(c);
		return;
	}

	/* the peer address identifies the node, as the datagram source did */
	if (getpeername(c->fd, (struct sockaddr *)&ss, &sl) == 0) {
		if (vsock)
			src_addr = ((struct sockaddr_vm *)&ss)->svm_cid;
		else
			src_addr = ((struct sockaddr_in *)&ss)->sin_addr.s_addr;
	}

	while ((len = frame_reader_next(&c->reader, &payload)) != 0) {
		if (len < 0 || len > BUFF_LEN) {
			print_debug(LOG_ERR, "corrupt or oversized frame, closing fd %d", c->fd);
			conn_close(c);
			return;
		}
		/* copy: the reader's buffer is not aligned for struct access */
		memcpy(msg, payload, len);
		process_welled_message(msg, len, src_addr, c->fd);
		if (c->fd < 0)
			return;
	}
}

/** handle readable sockets after select(): the listener and the connections */
static void stream_service(fd_set *fds)
{
	int i;

	if (FD_ISSET(myservfd, fds))
		stream_accept();
	for (i = 0; i < MAX_CONNS; i++) {
		if (conns[i].fd >= 0 && FD_ISSET(conns[i].fd, fds))
			stream_read(&conns[i]);
	}
}

/**
 *	Send one message to a node's welled or gelled.
 *	Datagram transports send to the node's address and the port of that
 *	program. The stream transport sends a frame on the connection the node
 *	opened; a node that has none is skipped (returns 0).
 *	@param which - WMASTERD_PORT_WELLED or WMASTERD_PORT_GELLED
 *	@return bytes sent, 0 if skipped, -1 on error
 */
static int send_to_node(struct client *node, int which, char *msg, int len)
{
	struct sockaddr_vm to_vm;
	struct sockaddr_in to_in;

	if (stream) {
		int fd = (which == WMASTERD_PORT_GELLED) ? node->gelled_fd : node->welled_fd;
		unsigned char *out;
		size_t n;
		ssize_t sent;

		if (fd < 0)
			return 0;
		out = malloc(FRAME_HDR_LEN + len);
		if (!out)
			return -1;
		n = frame_encode(out, FRAME_HDR_LEN + len, msg, len);
		sent = (n > 0) ? send(fd, (const char *)out, n, MSG_NOSIGNAL) : -1;
		free(out);
		if (sent != (ssize_t)n) {
			/* a partial frame would desynchronize the stream: drop it */
			struct conn *c = conn_by_fd(fd);

			if (c)
				conn_close(c);
			return -1;
		}
		return len;
	}

	if (vsock) {
		memset(&to_vm, 0, sizeof(to_vm));
		to_vm.svm_cid = node->address;
		to_vm.svm_port = htons(which);
		to_vm.svm_family = af;
		return sendto(send_sockfd, msg, len, 0,
				(struct sockaddr *)&to_vm, sizeof(struct sockaddr));
	}
	memset(&to_in, 0, sizeof(to_in));
	to_in.sin_addr.s_addr = node->address;
	to_in.sin_port = htons(which);
	to_in.sin_family = af;
	return sendto(send_sockfd, msg, len, 0,
			(struct sockaddr *)&to_in, sizeof(struct sockaddr));
}

/**
 *	Send NMEA sentence for current location to all nodes
 */
void send_nmea_to_nodes(void)
{
	struct client *curr;
	struct client *temp;
	int nmea_bytes;
	char *nmea;
	char *msg;
	int ret;
	int msg_len;
	struct message_hdr *hdr;
	struct in_addr ip;

	pthread_mutex_lock(&list_mutex);
	curr = head;
	nmea_bytes = 0;

	while (curr != NULL) {

		/* update coordinates */
		create_new_sentences(curr);

		ip.s_addr = curr->address;

		/* create message buffer */
		msg = malloc(sizeof(struct message_hdr) + NMEA_LEN);
		if (!msg) {
			perror("malloc");
			_exit(EXIT_FAILURE);
		}
		hdr = (struct message_hdr *)msg;
		memcpy(hdr->name, "gelled", 6);
		strncpy(hdr->version, (const char *)VERSION_STR, 8);
		hdr->dest_radio_id = curr->radio_id;
		hdr->netns = curr->netns;
		hdr->cmd = WMASTERD_UPDATE;
		char *ptr = msg + sizeof(struct message_hdr);

		/* rmc is minumum required nav data */
		nmea = curr->loc.nmea_rmc;
		nmea_bytes = strlen(nmea);
		msg_len = sizeof(struct message_hdr) + nmea_bytes;
		hdr->len = sizeof(struct message_hdr) + strlen(curr->loc.nmea_rmc);
		memcpy(ptr, nmea, nmea_bytes);

		/* send frame to this welled client */
		ret = send_to_node(curr, WMASTERD_PORT_GELLED, msg, msg_len);
		if (ret < 0) {
			goto err;
		}
		if (vsock) {
			print_debug(LOG_INFO, "sent %5d bytes to %16u radio %3d nmea: '%s'", ret, curr->address, hdr->dest_radio_id, nmea);
		} else {
			print_debug(LOG_INFO, "sent %5d bytes to %16s radio %3d nmea: '%s'", ret, inet_ntoa(ip), hdr->dest_radio_id, nmea);
		}

		/* transmission successful, send gga */
		/* gga provides altitude */
		nmea = curr->loc.nmea_gga;
		nmea_bytes = strlen(nmea);
		msg_len = sizeof(struct message_hdr) + nmea_bytes;
		hdr->len = sizeof(struct message_hdr) + strlen(curr->loc.nmea_gga);
		memcpy(ptr, nmea, nmea_bytes);
		ret = send_to_node(curr, WMASTERD_PORT_GELLED, msg, msg_len);
		if (ret < 0) {
			goto err;
		}
		if (vsock) {
			print_debug(LOG_INFO, "sent %5d bytes to %16u radio %3d nmea: '%s'", ret, curr->address, hdr->dest_radio_id, nmea);
		} else {
			print_debug(LOG_INFO, "sent %5d bytes to %16s radio %3d nmea: '%s'", ret, inet_ntoa(ip), hdr->dest_radio_id, nmea);
		}

		if (send_pashr) {
			/* send the PASHR message with pitch */
			nmea = curr->loc.nmea_pashr;
			nmea_bytes = strlen(nmea);
			msg_len = sizeof(struct message_hdr) + nmea_bytes;
			hdr->len = sizeof(struct message_hdr) + strlen(curr->loc.nmea_pashr);
			memcpy(ptr, nmea, nmea_bytes);
			ret = send_to_node(curr, WMASTERD_PORT_GELLED, msg, msg_len);
			if (ret < 0) {
				goto err;
			}
			if (vsock) {
				print_debug(LOG_INFO, "sent %5d bytes to %16u radio %3d nmea: '%s'", ret, curr->address, hdr->dest_radio_id, nmea);
			} else {
				print_debug(LOG_INFO, "sent %5d bytes to %16s radio %3d nmea: '%s'", ret, inet_ntoa(ip), hdr->dest_radio_id, nmea);
			}
		}
		if (curr != NULL)
			curr = curr->next;

		goto out;
err:
		if (verbose)
			sock_error("wmasterd: sendto");
		/* error sending to this node */
		if (vsock) {
			print_debug(LOG_ERR, "error sending nmea to %16u radio %3d", curr->address, curr->radio_id);
		} else {
			print_debug(LOG_ERR, "error sending nmea to %16s radio %3d", inet_ntoa(ip), curr->radio_id);
		}
		if (vsock) {
			print_debug(LOG_NOTICE, "del: %16u radio: %d room: %36s time: %d name: %s",
					curr->address, curr->radio_id, curr->room, curr->time, curr->name);
		} else {
			ip.s_addr = curr->address;
			print_debug(LOG_NOTICE, "del: %16s radio: %d room: %36s time: %d name: %s",
					inet_ntoa(ip), curr->radio_id, curr->room, curr->time, curr->name);
		}

		temp = curr->next;
		remove_node(curr->address, curr->radio_id);
		curr = temp;
out:
		free(msg);
	}
	pthread_mutex_unlock(&list_mutex);
}

/**
 *	Calculates the distance between two nodes
 *	@param node1 - struct for first node
 *	@param node2 - struct for second node
 */
int get_distance(struct client *node1, struct client *node2)
{
	int distance;
	double lat1;
	double lon1;
	double lat2;
	double lon2;
	double theta;
	double dist;
	double a;
	double c;

	lat1 = node1->loc.latitude;
	lon1 = node1->loc.longitude;
	lat2 = node2->loc.latitude;
	lon2 = node2->loc.longitude;

	a = degrees_to_radians(lat1);
	c = degrees_to_radians(lat2);

	theta = degrees_to_radians(lon1 - lon2);
	dist = sin(a) * sin(c) + cos(a) * cos(c) * cos(theta);
	dist = acos(dist);
	dist = radians_to_degrees(dist);
	dist = dist * 60 * 1.1515;
	dist = dist * 1.609344;
	dist = dist * 1000;

	distance = dist;

	print_debug(LOG_DEBUG, "%d meters between %s and %s",
			distance, node1->name, node2->name);


	return distance;
}

#ifndef _WIN32
/**
 *	@brief Blocks usr1 from interferring with non restartable syscalls
 *	@return void
 */
void block_signal(void)
{
	sigset_t intmask;

	if (sigemptyset(&intmask) == -1)
		perror("wmasterd: sigemptyset");
	else if (sigaddset(&intmask, SIGUSR1) == -1)
		perror("wmasterd: sigaddset");
	else if (sigprocmask(SIG_BLOCK, &intmask, NULL) < 0)
		perror("wmasterd: sigprocmask");
}

/**
 *	@brief Restores usr1 for use during restartable syscalls
 *	@return void
 */
void unblock_signal(void)
{
	sigset_t intmask;

	if (sigemptyset(&intmask) == -1)
		perror("wmasterd: sigemptyset");
	else if (sigaddset(&intmask, SIGUSR1) == -1)
		perror("wmasterd: sigaddset");
	else if (sigprocmask(SIG_UNBLOCK, &intmask, NULL) < 0)
		perror("wmasterd: sigprocmask");
}
#endif

/**
 *	@brief parses annotation field for roomid used by older STEPfwd
 *	@param annotation - pointer to annotation string
 *	@return status
 */
int parse_annotation(char *annotation, char *room)
{
	char *guestinfo;
	int line_len;

	line_len = 0;

	guestinfo = strtok(annotation, "|");
	while (guestinfo) {
		if (strncmp(guestinfo, "0Aroomid = ", 11) == 0) {
			line_len = strlen(guestinfo);
			strncpy(room, guestinfo + 11,
				line_len - 11);
			return 1;
		}
		guestinfo = strtok(NULL, "|");
	}
	return 0;
}

/*
 *	@brief Parse the vmx file for cid, annotion,
 *	and guestinfo lines
 *	@param vmx - pointer to path of vmx file
 *	@param srchost - cid of vm
 *	@param id - will return id
 *	@param name - will return name
 *	@param uuid - will return uuid
 *	@return success/failure
 */
int parse_vmx(char *vmx, unsigned int srchost, char *room, char *name, char *uuid)
{
	FILE *fp;
	unsigned int cid;
	int value;
	char cid_string[16];
	char annotation[LINE_BUF];
	char line[LINE_BUF];
	int line_len;
	char vmx_file[1024];

	cid = 0;
	value = 0;
	line_len = 0;
	memset(line, 0, LINE_BUF);
	memset(cid_string, 0, 16);
	memset(annotation, 0, LINE_BUF);
	memset(vmx_file, 0, 1024 );

	/* remove quotes from vmx file name (windows issue) */
	int vmx_size;
	int pos;
	int newpos;
	int room_found;

	vmx_size = strnlen(vmx, 1024);
	newpos = 0;
	room_found = 0;

	for (pos = 0; pos < vmx_size; pos++) {
		if (vmx[pos] == '\"') {
			continue;
		}
		vmx_file[newpos] = vmx[pos];
		newpos++;
	}

	fp = fopen(vmx_file, "r");

	if (!fp) {
		perror("wmasterd: fopen");
		print_debug(LOG_ERR, "could not open vmx %s", vmx_file);
		list_nodes();
		return 0;
	}

	while (fgets(line, LINE_BUF, fp)) {
		if (strncmp(line, "vmci0.id = ", 11) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(cid_string, 16, line, line_len, 12, 2);
			sscanf(cid_string, "%d", &value);
			cid = (unsigned int)value;
		} else if (strncmp(line, "annotation = ", 13) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(annotation, LINE_BUF, line, line_len, 0, 0);
		} else if (strncmp(line, "displayName = ", 14) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(name, NAME_LEN, line, line_len, 15, 2);
		} else if (strncmp(line, "uuid.location = ", 16) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(uuid, UUID_LEN, line, line_len, 17, 2);
		} else if (strncmp(line, "guestinfo.roomid = ", 19) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(room, UUID_LEN, line, line_len, 20, 2);
			room_found = 1;
		/* isolationTag overrides roomid */
		} else if (strncmp(line,
					"guestinfo.isolationTag = ", 25) == 0) {
			line_len = strnlen(line, LINE_BUF);
			copy_field(room, UUID_LEN, line, line_len, 26, 2);
			room_found = 1;
		}
	}
	fclose(fp);

	/* find the room id */
	if (cid == srchost) {
		print_debug(LOG_DEBUG, "cid %16u is a match for name %s",
				cid, name);
		/* guestinfo variables not found (they override annotation */
		if (!room_found) {
			/* parse the room id out of the annotation line */
			if (!parse_annotation(annotation, room)) {
				/* set room to 0 if not found */
				strncpy(room, "0", 2);
			}
		}
		print_debug(LOG_DEBUG, "cid %16u is in room %s", cid, room);
		return 1;
	}

	return 0;
}

/*
 *	@brief Get roomid and vm name
 *	@param srchost - cid of welled client
 *	@param id - used to store room id of vm
 *	@param name - used to store name of vm
 *	@param uuid - used to store uuid of vm
 *	@return void
 */
void get_vm_info(unsigned int srchost, char *room, char *name, char *uuid)
{
	FILE *pipe;
	char line[1024];
	char vmx[1024];
	int line_len;
	int ret;
	int room_found;

	ret = 0;
	line_len = 0;
	memset(line, 0, 1024);
	room_found = 0;

#ifdef _WIN32
	/*
	 * the vmrun.exe command returns the list of running vms for the
	 * user which ran vmrun.exe.
	 */
	pipe = popen("\"C:/Program Files (x86)/VMware/VMware Workstation/vmrun.exe\" list", "rt");
#else
	if (esx) {
		pipe = popen("/bin/esxcli vm process list", "r");
	} else {
		if (verbose)
			printf("wmasterd: does not open vmx on linux\n");
		/* TODO: implement check for linux host
		 * this would be a machine running workstation
		 */
		pipe = NULL;
	}
#endif

	if (!pipe) {
		perror("wmasterd: pipe");
		print_debug(LOG_ERR, "error: popen failed to produce pipe");
		memset(room, 0, UUID_LEN);
		return;
	}

	while (fgets(line, 1024, pipe)) {
		memset(vmx, 0, 1024);
		memset(name, 0, NAME_LEN);
		memset(uuid, 0, UUID_LEN);
		memset(room, 0, UUID_LEN);
#ifdef _WIN32

		/* continue if room found or first line of output */
		if (strncmp(line, "Total", 5) == 0)
			continue;
		remove_newline(line);	/* this wrote line[-1] on an empty line */
		snprintf(vmx, 1024, "\"%s\"", line);
		if (parse_vmx(vmx, srchost, room, name, uuid))
			room_found = 1;
#else
		/* continue if room found or this is not a config file line */
		if (strncmp(line, "   Config File:", 15) != 0)
			continue;
		line_len = strnlen(line, 1024);
		copy_field(vmx, 1024, line, line_len, 16, 1);
		if (parse_vmx(vmx, srchost, room, name, uuid))
			room_found = 1;
#endif
		if (room_found)
			break;
	}
	if (!room_found) {
		strncpy(room, "0", 2);
		print_debug(LOG_DEBUG, "no room found for %d in vmx file", srchost);
	}

#ifdef _WIN32
	ret = _pclose(pipe);
#else
	ret = pclose(pipe);
#endif

	if (ret < 0)
		perror("wmasterd: pclose");
}

/**
 *	@brief Adds a node to the linked list
 *	@param vsock - whether address is CID or IP, 1 if CID
 *	@param srchost - the CID of the guest node vm
 *	@param room - the room uuid of the vm
 *	@param vm_name - the name of the vm
 *	@param uuid - the uuid of the vm
 *  @param socket - the initial socket for the connection
 *  @param radio_id - the id of the radio
 *	@return void
 */
void add_node(unsigned int srchost, char *vm_room, char *vm_name, char *uuid, int radio_id)
{
	struct client *node;
	struct client *curr;
	char buf[1024];
	unsigned int address;
	double lat;
	double lon;
	double alt;
	double sog;
	double cog;
	double pit;
	int ret;
	int matched;
	char name[NAME_LEN];
	char room[UUID_LEN];
	struct in_addr ip;
	char ip_address[16];

	ip.s_addr = srchost;
	matched = 0;
	memset(ip_address, 0, 16);

	/* create new node */
	node = malloc(sizeof(struct client));
	if (!node) {
		print_debug(LOG_ERR, "error: out of memory adding a node");
		return;
	}
	node->address = srchost;
	node->radio_id = radio_id;
	node->welled_fd = -1;
	node->gelled_fd = -1;
	node->next = NULL;
	node->time = time(NULL);
	memset(&node->loc, 0, sizeof(struct location));
	memset(node->name, 0, NAME_LEN);
	memset(node->uuid, 0, UUID_LEN);
	memset(node->room, 0, UUID_LEN);
	strncpy(node->name, vm_name, NAME_LEN - 1);
	strncpy(node->uuid, uuid, UUID_LEN - 1);
	strncpy(node->room, vm_room, UUID_LEN - 1);

	/* default to Pittsburgh */
	node->loc.latitude = 40.442;	/* DD.DDDD*/
	node->loc.longitude = -80.015;	/* DD.DDDD*/
	node->loc.altitude = 0;		/* meters */
	node->loc.velocity = 0;		/* knots */
	node->loc.heading = 0;		/* degrees */
	node->loc.altitude = 0;		/* meters */
	node->loc.pitch = 0;		/* degrees */

	/* add node to cache file */
	if (cache) {
		if (vsock) {
			print_debug(LOG_DEBUG, "checking cache file for node %16u radio %d", srchost, radio_id);
		} else {
			print_debug(LOG_DEBUG, "checking cache file for node %16s radio %d", inet_ntoa(ip), radio_id);
		}

		pthread_mutex_lock(&file_mutex);

		fseek(cache_fp, 0, SEEK_SET);

		/* TODO: update the cache file to include alt and pitch */

		while (((fgets(buf, 1024, cache_fp)) != NULL) && (!matched)) {
			/* a short line leaves some of these unset, and they are
			 * still read below (the name when only 9 items parse) */
			address = 0;
			lat = lon = alt = sog = cog = pit = 0;
			memset(name, 0, NAME_LEN);
			memset(room, 0, UUID_LEN);
			memset(ip_address, 0, sizeof(ip_address));
			if (vsock) {
				ret = sscanf(buf, "%u %d %36s %lf %lf %lf %lf %lf %lf %1023s",
						&address, &radio_id, room, &lat, &lon, &alt, &sog, &cog, &pit, name);
			} else {
				ret = sscanf(buf, "%15s %d %36s %lf %lf %lf %lf %lf %lf %1023s",
						ip_address, &radio_id, room, &lat, &lon, &alt, &sog, &cog, &pit, name);
			}
			remove_newline(buf);
			print_debug(LOG_DEBUG, "parsed %d items for '%s'", ret, buf);
			if ((ret != 10) && (ret != 9)) {
				print_debug(LOG_ERR, "only parsed %d variables for '%s'", ret, buf);
				if (verbose) {
					if (vsock) {
						printf("addr: %u\n", address);
					} else {
						printf("addr: %s\n", ip_address);
					}
					printf("room:  %s\n", room);
					printf("radio: %d\n", radio_id);
					printf("lat:   %f\n", lat);
					printf("lon:   %f\n", lon);
					printf("alt:   %f\n", alt);
					printf("sog:   %f\n", sog);
					printf("cog:   %f\n", cog);
					printf("pit:   %f\n", pit);
					printf("name:  %s\n", name);
				}
				continue;
			} else if (vsock && ((address == srchost) && (radio_id == node->radio_id))) {
				print_debug(LOG_INFO, "vsock node found in cache file %16u radio %d", address, radio_id);
				/* load values from cache file */
				node->loc.latitude = lat;	/* DD.DDDD*/
				node->loc.longitude = lon;	/* DD.DDDD*/
				node->loc.altitude = alt;	/* meters */
				node->loc.velocity = sog;	/* knots */
				node->loc.heading = cog;	/* degrees */
				node->loc.pitch = pit;		/* degrees */
				if (strnlen(vm_name, NAME_LEN) == 0) {
					copy_str(node->name, name, NAME_LEN);
				}
				break;
			} else if (!vsock && ((strncmp(ip_address, inet_ntoa(ip), 16) == 0) && (radio_id == node->radio_id))) {
				print_debug(LOG_INFO, "ipv4 node found in cache file %16s radio %d", ip_address, radio_id);
				matched = 1;
				/* load values from cache file */
				node->loc.latitude = lat;	/* DD.DDDD*/
				node->loc.longitude = lon;	/* DD.DDDD*/
				node->loc.altitude = alt;	/* meters */
				node->loc.velocity = sog;	/* knots */
				node->loc.heading = cog;	/* degrees */
				node->loc.pitch = pit;		/* degrees */
				if (strnlen(vm_name, NAME_LEN) == 0) {
					copy_str(node->name, name, NAME_LEN);
				}
				break;
			} else {
				print_debug(LOG_DEBUG, "this line does not match the node");
				continue;
			}

		}

		if (!matched) {
			char *format_ipv4 = "%-16s %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
			char *format_vsock = "%-16u %-5d %-36s %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
			print_debug(LOG_DEBUG, "adding node to the cache file");
			fseek(cache_fp, 0, SEEK_END);
			if (vsock) {
				fprintf(cache_fp,
					format_vsock,
					node->address, node->radio_id, node->room,
					node->loc.latitude, node->loc.longitude,
					node->loc.altitude, node->loc.velocity,
					node->loc.heading, node->loc.pitch,
					node->name);
			} else {
				fprintf(cache_fp,
					format_ipv4,
					inet_ntoa(ip), node->radio_id, node->room,
					node->loc.latitude, node->loc.longitude,
					node->loc.altitude, node->loc.velocity,
					node->loc.heading, node->loc.pitch,
					node->name);
			}
			fflush(cache_fp);
		}

		pthread_mutex_unlock(&file_mutex);
	}


	if (head == NULL) {
		/* add first node */
		head = node;
	} else {
		/* traverse to end of list */
		curr = head;
		while (curr->next != NULL) {
			curr = curr->next;
		}
		/* add to node to end of list */
		curr->next = node;
	}
	if (vsock) {
		print_debug(LOG_NOTICE, "add: %16u radio: %5d room: %36s time: %d name: %s",
				srchost, node->radio_id, node->room, node->time, node->name);
	} else {
		print_debug(LOG_NOTICE, "add: %16s radio: %5d room: %36s time: %d name: %s",
				inet_ntoa(ip), node->radio_id, node->room, node->time, node->name);
	}

}

/**
 *	@brief Searches the linked list for a given node
 *	@param srchost - CID/IP of the guest
 *	@return returns the node
 */
struct client *get_node_by_radio(unsigned int srchost, int radio_id)
{
	struct client *curr;

	curr = head;

	while (curr != NULL) {
		if ((curr->address == srchost) && (curr->radio_id == radio_id)) {
			curr->time = time(NULL);
			return curr;
		}
		curr = curr->next;
	}

	return NULL;
}

/**
 *	@brief Searches the linked list for a given node
 *	@param srchost - CID/IP of the guest
 *	@param srcport - port number
 *	@return returns the node
 */
struct client *get_node_by_address(unsigned int srchost)
{
	struct client *curr;

	curr = head;

	while (curr != NULL) {
		if (curr->address == srchost) {
			curr->time = time(NULL);
			return curr;
		}
		curr = curr->next;
	}

	return NULL;
}

/**
 *	@brief Removes old, presumably inactive nodes
 *	@return void
 */
void clear_inactive_nodes(void)
{
	struct client *curr;
	struct client *prev;
	int age;
	int now;

	age = 0;
	curr = head;
	prev = NULL;
	now = time(NULL);

	while (curr != NULL) {
		age = now - curr->time;
		if (age > 300) {
			struct in_addr ip;
			ip.s_addr = curr->address;

			if (vsock) {
				print_debug(LOG_INFO, "node: %16u stale at %d sec",
						curr->address, age);
			} else {
				print_debug(LOG_INFO, "node: %16s stale at %d sec",
						inet_ntoa(ip), age);
			}
			/* delete node */
			if (prev == NULL)
				head = curr->next;
			else
				prev->next = curr->next;

			if (vsock) {
				print_debug(LOG_NOTICE, "del: %16u room: %36s time: %d name: %s", curr->address, curr->room, curr->time, curr->name);
			} else {
				print_debug(LOG_NOTICE, "del: %16s room: %36s time: %d name: %s", inet_ntoa(ip), curr->room, curr->time, curr->name);
			}

			free(curr);
			print_debug(LOG_DEBUG, "removed stale node");
			return;
		}
		prev = curr;
		curr = curr->next;
	}
}

/**
 *
 */
struct client *get_node_by_name(char *name)
{
	struct client *curr;

	curr = head;

	print_debug(LOG_DEBUG, "searching for node with name %s", name);

	while (curr != NULL) {
		if (strncmp(curr->name, name, NAME_LEN - 1) == 0) {
			return curr;
		}
		curr = curr->next;
	}

	print_debug(LOG_DEBUG, "no node found with name %s", name);

	return NULL;
}

void print_node(struct client *curr)
{
	struct in_addr ip;
	char *header = "%-16s %-6s %-36s %-4s %-9s %-10s %-6s %-8s %-6s %-6s %-s\n";
	char *format_ipv4 =  "%-16s %-6d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
	char *format_vsock = "%-16u %-6d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";

	printf(header, "addr:", "radio:", "room:", "age:", "lat:", "lon:", "alt:", "sog:", "cog:", "pitch:", "name:");

	int age = time(NULL) - curr->time;
	if (vsock) {
		printf(format_vsock,
				curr->address, curr->radio_id,
				curr->room, age,
				curr->loc.latitude, curr->loc.longitude,
				curr->loc.altitude,
				curr->loc.velocity,
				curr->loc.heading,
				curr->loc.pitch,
				curr->name);
	} else {
		ip.s_addr = curr->address;
		printf(format_ipv4,
				inet_ntoa(ip), curr->radio_id,
				curr->room, age,
				curr->loc.latitude, curr->loc.longitude,
				curr->loc.altitude,
				curr->loc.velocity,
				curr->loc.heading,
				curr->loc.pitch,
				curr->name);
	}
}

/**
 *	@brief Lists the nodes in the linked list
 *	@return void
 */
void list_nodes(void)
{
	struct client *curr;
	FILE *fp;
	int age;
	struct in_addr ip;
	char *header = "%-16s %-6s %-36s %-4s %-9s %-10s %-6s %-8s %-6s %-6s %-s\n";
	char *format_ipv4 =  "%-16s %-6d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";
	char *format_vsock = "%-16u %-6d %-36s %-4d %-9.6f %-10.6f %-6.0f %-8.2f %-6.2f %-6.2f %-s\n";

	curr = head;
	fp = fopen("/tmp/wmasterd.status", "w");

	if (!fp && esx) {
		perror("wmasterd: fopen");
		print_debug(LOG_WARNING, "could not open /tmp/wmasterd.status");
	}

	if (fp) {
		fprintf(fp, header, "addr:", "radio:", "room:", "age:", "lat:", "lon:", "alt:", "sog:", "cog:", "pitch:", "name:");
	} else {
		printf(header, "addr:", "radio:", "room:", "age:", "lat:", "lon:", "alt:", "sog:", "cog:", "pitch:", "name:");
	}

	while (curr != NULL) {
		age = time(NULL) - curr->time;
		if (fp) {
			if (vsock) {
				fprintf(fp, format_vsock,
					curr->address, curr->radio_id,
					curr->room, age,
					curr->loc.latitude, curr->loc.longitude,
					curr->loc.altitude,
					curr->loc.velocity,
					curr->loc.heading,
					curr->loc.pitch,
					curr->name);
			} else {
				ip.s_addr = curr->address;
				fprintf(fp, format_ipv4,
					inet_ntoa(ip), curr->radio_id,
					curr->room, age,
					curr->loc.latitude, curr->loc.longitude,
					curr->loc.altitude,
					curr->loc.velocity,
					curr->loc.heading,
					curr->loc.pitch,
					curr->name);
			}
		} else {
			if (vsock) {
				printf(format_vsock,
						curr->address, curr->radio_id,
						curr->room, age,
						curr->loc.latitude, curr->loc.longitude,
						curr->loc.altitude,
						curr->loc.velocity,
						curr->loc.heading,
						curr->loc.pitch,
						curr->name);
			} else {
				ip.s_addr = curr->address;
				printf(format_ipv4,
						inet_ntoa(ip), curr->radio_id,
						curr->room, age,
						curr->loc.latitude, curr->loc.longitude,
						curr->loc.altitude,
						curr->loc.velocity,
						curr->loc.heading,
						curr->loc.pitch,
						curr->name);
			}
		}
		curr = curr->next;

	}

	if (fp)
		fclose(fp);
}

/**
 *	@brief Removed a node from the linked list
 *	@param dsthost - CID of the guest
 *	@param radio_id - radio to be removed
 *	@return void
 */
void remove_node(unsigned int dsthost, int radio_id)
{
	if (vsock) {
		print_debug(LOG_DEBUG, "remove_node %d radio %d", dsthost, radio_id);
	} else {
		struct in_addr ip;
		ip.s_addr = dsthost;
		print_debug(LOG_DEBUG, "remove_node %s radio %d", inet_ntoa(ip), radio_id);
	}

	struct client *curr;
	struct client *prev;
	char name[NAME_LEN];
	char room[UUID_LEN];
	int time;
	struct in_addr ip;

	time = 0;
	memset(name, 0, NAME_LEN);
	memset(room, 0, UUID_LEN);
	curr = head;
	prev = NULL;

	/* traverse while not null and no match */
	while (curr != NULL && !((curr->address == dsthost) && (curr->radio_id == radio_id))) {
		prev = curr;
		curr = curr->next;
	}

	/* exit if we hit the end of the list */
	if (curr == NULL) {
		print_debug(LOG_INFO, "node not found: %16u", dsthost);
		return;
	}

	copy_str(room, curr->room, UUID_LEN);
	copy_str(name, curr->name, NAME_LEN);
	time = curr->time;

	/* delete node */
	if (prev == NULL)
		head = curr->next;
	else
		prev->next = curr->next;

	free(curr);

	if (vsock) {
		print_debug(LOG_NOTICE, "del: %16u radio: %d room: %36s time: %d name: %s",
				dsthost, radio_id, room, time, name);
	} else {
		ip.s_addr = dsthost;
		print_debug(LOG_NOTICE, "del: %16s radio: %d room: %36s time: %d name: %s",
				inet_ntoa(ip), radio_id, room, time, name);
	}
}


#ifndef _WIN32
/**
 *	@brief is this one of our own IPv4 addresses?
 *	@param addr - address to test
 *	@return 1 when it is ours, 0 otherwise
 */
static int address_is_local(struct in_addr addr)
{
	struct ifaddrs *ifa;
	struct ifaddrs *cur;
	int found = 0;

	if (getifaddrs(&ifa) < 0)
		return 0;

	for (cur = ifa; cur != NULL && !found; cur = cur->ifa_next) {
		struct sockaddr_in *sin = (struct sockaddr_in *)cur->ifa_addr;

		if (sin && sin->sin_family == AF_INET &&
				sin->sin_addr.s_addr == addr.s_addr)
			found = 1;
	}
	freeifaddrs(ifa);

	return found;
}

/**
 *	@brief is this a broadcast address of one of our interfaces?
 *	Derived from the address and netmask: ifa_broadaddr cannot be used,
 *	because on an interface without a broadcast address it aliases
 *	ifa_addr, which would make every unicast address look like one.
 *	@param addr - address to test
 *	@return 1 when it is a broadcast address, 0 otherwise
 */
static int address_is_broadcast(struct in_addr addr)
{
	struct ifaddrs *ifa;
	struct ifaddrs *cur;
	int found = 0;

	if (addr.s_addr == htonl(INADDR_BROADCAST))
		return 1;

	if (getifaddrs(&ifa) < 0)
		return 0;

	for (cur = ifa; cur != NULL && !found; cur = cur->ifa_next) {
		struct sockaddr_in *sin = (struct sockaddr_in *)cur->ifa_addr;
		struct sockaddr_in *mask = (struct sockaddr_in *)cur->ifa_netmask;

		if (!sin || sin->sin_family != AF_INET || !mask)
			continue;
		if (!(cur->ifa_flags & IFF_BROADCAST))
			continue;
		/* a /32 has no broadcast address of its own */
		if (mask->sin_addr.s_addr == 0xffffffff)
			continue;
		if ((sin->sin_addr.s_addr | ~mask->sin_addr.s_addr) == addr.s_addr)
			found = 1;
	}
	freeifaddrs(ifa);

	return found;
}

void send_to_hosts(char *buf, int bytes, char *room)
{
	/* this used to require esx as well, so -b did nothing on Linux */
	if (!broadcast)
		return;

	char *buffer;
	char temp[UUID_LEN + 1];
	struct sockaddr_in dest_addr;
	int sock_opts;
	int sockfd;
	int bytes_sent;

	/* create packet data */
	buffer = malloc(bytes + UUID_LEN);
	if (!buffer) {
		print_debug(LOG_ERR, "cannot malloc relay buffer");
		return;
	}
	memcpy(buffer, buf, bytes);
	snprintf(temp, UUID_LEN + 1, ":%s", room);
	memcpy(buffer + bytes, temp, UUID_LEN);

	/* set destination address */
	memset(&dest_addr, 0, sizeof(struct sockaddr_in));
	dest_addr.sin_family = AF_INET;
	inet_pton(AF_INET, broadcast_addr, &dest_addr.sin_addr.s_addr);
	dest_addr.sin_port = htons(2018);

	/* setup socket */
	sock_opts = 1;
	sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (sockfd < 0) {
		sock_error("wmasterd: socket");
		print_debug(LOG_ERR, "error: could not create udp socket");
		free(buffer);
		return;
	}
	setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR|SO_BROADCAST,
		(const char *)&sock_opts, sizeof(int));

	/* send packet */
	bytes_sent = sendto(sockfd, buffer, bytes + UUID_LEN, 0,
			(const struct sockaddr *)&dest_addr,
			sizeof(dest_addr));
	if (bytes_sent < 0)
		sock_error("wmasterd: sendto\n");
	else
		print_debug(LOG_DEBUG, "sent %5d bytes to host: %s",
				bytes_sent, broadcast_addr);

	/* cleanup */
	close(sockfd);
	free(buffer);
}
#endif

/**
 *	@brief Sends message to all nodes in linked list
 *	@param buf - message data
 *	@param bytes - size of message data
 *	@param room - the uuid of the room
 *	@param node - the struct client node that sent the data
 *	@return void - assumes success
 */
void relay_to_nodes(char *buf, int bytes, struct client *node, int relayed)
{
	struct client *curr;
	struct client *temp;
	int age;
	int now;
	int distance;
	int bytes_sent;
	struct in_addr ip;

	curr = head;
	age = 0;
	now = time(NULL);

	//print_debug(LOG_DEBUG, "sending to nodes in room %s", node->room);

	while (curr != NULL) {
		age = now - curr->time;
		ip.s_addr = curr->address;

		/* skip node is its the same node */
		if ((node->address == curr->address) && (node->radio_id == curr->radio_id)) {
			if (vsock) {
				print_debug(LOG_INFO, "skipped sending to node:    %16u room: %6s radio: %3d",
						curr->address, curr->room, curr->radio_id);
			} else {
				print_debug(LOG_INFO, "skipped sending to node:    %16s room: %6s radio: %3d",
						inet_ntoa(ip), curr->room, curr->radio_id);
			}
			curr = curr->next;
			continue;
		} else if (check_room && (strncmp(
					curr->room, node->room, UUID_LEN - 1) != 0)) {
			/* skip node if room differs */
			if (vsock) {
				print_debug(LOG_INFO, "skipped: %16u radio %d room: %36s",
						curr->address, curr->radio_id, curr->room);
			} else {
				print_debug(LOG_INFO, "skipped %16s radio %d room: %36s",
						inet_ntoa(ip), curr->radio_id, curr->room);
			}
			curr = curr->next;
			continue;
		} else if (age > 300) {
			/* save our place */
			temp = curr->next;

			/* remove stale node */
			print_debug(LOG_DEBUG, "stale node found");
			remove_node(curr->address, curr->radio_id);

			/* go to next node */
			curr = temp;
			continue;
		} else if ((curr->radio_id < 0) || (curr->radio_id > 99)) {
			/* invalid radio */
			curr = curr->next;
			continue;
		}

		/* send frame to this welled client */
		if (send_distance && relayed) {
			/* a frame from another wmasterd host carries no position for
			 * the node that sent it, so whether it is in range cannot be
			 * judged here: deliver it with the distance marked unknown */
			distance = -1;
		} else if (send_distance) {
			/* determine distance between the nodes */
			if (curr == node) {
				distance = 0;
			} else {
				distance = get_distance(curr, node);
			}
			/* skip nodes out of range */
			if ((distance > 2500) || (distance < 0)) {
				curr = curr->next;
				continue;
			}
		} else {
			distance = -1;
		}

		/* add the distance to the buf */
		struct message_hdr *hdr = (struct message_hdr *)buf;
		hdr->distance = distance;
		/* add the dest radio id to the message */

		hdr->src_addr = node->address;
		hdr->dest_radio_id = curr->radio_id;

		/* send frame to this welled client */
		bytes_sent = send_to_node(curr, WMASTERD_PORT_WELLED, buf, bytes);
		if (bytes_sent < 0) {
			if (verbose) {
				sock_error("wmasterd: sendto");
				print_debug(LOG_ERR, "error: name %s cid %d bytes %d", curr->name, curr->address, bytes + 12);
				print_node(curr);
			}
			/* since powering off a VM results in this error
			* we should remove the node from list
			*/
			temp = curr->next;
			remove_node(curr->address, curr->radio_id);
			curr = temp;
			continue;
		} else {
			if (vsock) {
				print_debug(LOG_INFO, "sent %5d bytes to node:   %16u room: %6s radio: %3d distance: %4d origin: %16u %d",
						bytes, curr->address, curr->room, hdr->dest_radio_id, hdr->distance, hdr->src_addr, hdr->src_radio_id);
			} else {
				struct in_addr origin_ip;
				origin_ip.s_addr = hdr->src_addr;
				char welled[16];
				char origin[16];
				memcpy(welled, inet_ntoa(ip), 16);
				memcpy(origin, inet_ntoa(origin_ip), 16);
				print_debug(LOG_INFO, "sent %5d bytes to node:   %16s room: %6s radio: %3d distance: %4d origin: %16s %d",
						bytes, welled, curr->room, hdr->dest_radio_id, hdr->distance, origin, hdr->src_radio_id);
			}
			curr = curr->next;
			continue;
		}
	}
}

/**
 *	@brief Frees all of the nodes in the linked list
 *	@return void - assumes success
 */
void free_list(void)
{
	struct client *temp = NULL;
	struct client *curr = NULL;

	curr = head;

	while (curr != NULL) {
		temp = curr;
		curr = curr->next;
		free(temp);
	}

	head = NULL;
}

#ifndef _WIN32
/**
 *	@brief Signal handler which prints nodes
 *	@return void
 */
void usr1_handler(void)
{
	print_status = 1;
}

/**
 *	@brief Signal handler which causes program to exit
 *	@return void - calls exit()
 */
void signal_handler(void)
{
	running = 0;
}
#endif

/**
 *
 */
void update_node_info(struct client *node, struct update_2 *data)
{
	int update_file;

	update_file = 0;

	/* TODO make sure we dont lose existing name */

	if ((strnlen(data->name, NAME_LEN) > 0) &&
			(strnlen(data->name, NAME_LEN) > 0)) {
		copy_str(node->name, data->name, NAME_LEN);
		update_file = 1;
	} else {
		print_debug(LOG_DEBUG, "no name in update");
	}

	if ((strnlen(data->room, UUID_LEN) > 0) &&
			(strncmp(node->room, data->room, UUID_LEN - 1) != 0)) {
		copy_str(node->room, data->room, UUID_LEN);
		update_file = 1;
	} else {
		print_debug(LOG_DEBUG, "no room in update");
	}

	if (update_file) {
		print_debug(LOG_INFO, "node name %s room %s", node->name, node->room);
		update_cache_file_info(node);
	}
}

#ifndef _WIN32
void *recv_from_hosts(void *arg)
{

	char *buffer;
	struct client node;
	char src_host[16];
	char buf[BUFF_LEN];
	int sockfd;
	int bytes;
	struct sockaddr_in bindaddr;
	struct sockaddr_in cliaddr;
	socklen_t addrlen;

	addrlen = sizeof(struct sockaddr);
	memset(&cliaddr, 0, sizeof(cliaddr));
	memset(&bindaddr, 0, sizeof(bindaddr));

	// create socket
	sockfd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (sockfd < 0) {
		sock_error("wmasterd: socket");
		printf("wmasterd: could not create udp listen socket\n");
		exit(EXIT_FAILURE);
	}

	bindaddr.sin_family = AF_INET;
	bindaddr.sin_addr.s_addr = htonl(INADDR_ANY);
	bindaddr.sin_port = htons(2018);

	// bind
	if (bind(sockfd, (struct sockaddr *)&bindaddr, sizeof(bindaddr)) < 0) {
		sock_error("wmasterd: bind");
		/* carrying on here left the relay silently one-way */
		print_debug(LOG_ERR,
			"error: cannot bind the host relay port 2018; frames from other wmasterd hosts will not arrive");
		close(sockfd);
		return ((void *)0);
	}

	while (running) {

		// recv packet
		bytes = recvfrom(sockfd, (char *)buf, BUFF_LEN, 0,
				(struct sockaddr *)&cliaddr, &addrlen);
		if (bytes < 0)
			continue;

		/* our own broadcast comes back to us: relaying it would send every
		 * frame back to the node that sent it, which breaks association */
		if (relay_is_broadcast && address_is_local(cliaddr.sin_addr))
			continue;

		inet_ntop(AF_INET, &cliaddr.sin_addr, src_host, sizeof(src_host));
		if (verbose) {
			print_debug(LOG_DEBUG, "recv %5d bytes from src host: %s",
				bytes, src_host);
		}
		/* message = payload + room (UUID_LEN bytes, see send_to_hosts) */
		if (bytes <= UUID_LEN)
			continue;
		bytes -= UUID_LEN;
		/* relay_to_nodes() reads address and radio_id to skip the sender */
		memset(&node, 0, sizeof(node));
		memcpy(node.room, buf + bytes, UUID_LEN);
		node.room[UUID_LEN - 1] = '\0';
		buffer = malloc(bytes);
		if (!buffer)
			continue;
		memcpy(buffer, buf, bytes);

		/* lock list and send */
		pthread_mutex_lock(&list_mutex);
		relay_to_nodes(buffer, bytes, &node, 1);
		pthread_mutex_unlock(&list_mutex);

		/* cleanup */
		free(buffer);
	}

	close(sockfd);
	return ((void *)0);
}
#endif

/**
 *	@brief receive and process vmci packets from client nodes
 *	@return void - assumes success
 */
void recv_from_welled(void)
{
	char buf[VMCI_BUFF_LEN];
	int bytes;
	socklen_t client_len;
	struct sockaddr_vm client_vm;
	struct sockaddr_in client_in;
	unsigned int src_addr;

	if (vsock) {
		client_len = sizeof(client_vm);
		memset(&client_vm, 0, client_len);
	} else {
		client_len = sizeof(client_in);
		memset(&client_in, 0, client_len);
	}

	if (vsock) {
		bytes = recvfrom(myservfd, (char *)buf, BUFF_LEN, 0,
				(struct sockaddr *)&client_vm, &client_len);
	} else {
		bytes = recvfrom(myservfd, (char *)buf, BUFF_LEN, 0,
				(struct sockaddr *)&client_in, &client_len);
	}
	if (bytes < 0) {
		print_debug(LOG_ERR, "recvfrom failed");
		return;
	}

	if (vsock) {
		src_addr = client_vm.svm_cid;
	} else {
		src_addr = client_in.sin_addr.s_addr;
	}

	process_welled_message(buf, bytes, src_addr, -1);
}

/**
 *	Handle one message from a welled or gelled, however it arrived.
 *	@param buf - the message
 *	@param bytes - its length
 *	@param src_addr - the sender's CID or IPv4 address
 *	@param fd - the stream connection it came on, or -1 for a datagram
 */
static void process_welled_message(char *buf, int bytes, unsigned int src_addr, int fd)
{
	char room[UUID_LEN];
	char old_room[UUID_LEN];
	char name[NAME_LEN];
	char uuid[UUID_LEN];
	struct client *node;
	int radio_id;
	struct in_addr ip;

	ip.s_addr = src_addr;

	struct message_hdr *hdr = (struct message_hdr *)buf;
	// TODO what if we have invalid header?
	if ((hdr->src_radio_id < 0) || (hdr->src_radio_id > 99)) {
		/* invalid, no radios passed */
		print_debug(LOG_ERR, "invalid radio_id %d", hdr->src_radio_id);
		return;
	}
	radio_id = hdr->src_radio_id;

	memset(room, 0, UUID_LEN);
	memset(old_room, 0, UUID_LEN);
	memset(name, 0, NAME_LEN);
	memset(uuid, 0, UUID_LEN);

	strncpy(room, "0", UUID_LEN);
	strncpy(name, "UNKNOWN", NAME_LEN);

	if (vsock && check_room) {
		// TODO update to send CID in the header even when IP, then we can lookup via vmx again
		get_vm_info(src_addr, room, name, uuid);
	}

	node = get_node_by_radio(src_addr, radio_id);
	if (!node) {
		print_debug(LOG_DEBUG, "no nodes exist for this host with radio id: %d", hdr->src_radio_id);
		copy_str(old_room, room, UUID_LEN);
		if (vsock) {
			get_vm_info(src_addr, room, name, uuid);
		}
		add_node(src_addr, room, name, uuid, radio_id);
		node = get_node_by_radio(src_addr, radio_id);
		if (!node) {
			print_debug(LOG_ERR, "error processing connection and setting node");
			return;
		}
	} else if (update_room && check_room && vsock) {
		print_debug(LOG_DEBUG, "checking vmx for room update");
		/* check for room change if room enforced */
		copy_str(old_room, node->room, UUID_LEN);
		if (vsock) {
			get_vm_info(src_addr, room, name, uuid);
		}
		if (strncmp(old_room, room, UUID_LEN  - 1) != 0) {
			remove_node(src_addr, radio_id);
			add_node(src_addr, room, name, uuid, radio_id);
			/* make sure we updated the node */
			node = get_node_by_radio(src_addr, radio_id);
			if (!node) {
				print_debug(LOG_ERR, "error: updating node %16u radio %d", src_addr, radio_id);
				return;
			}
		}
	}

	/* stream transport: remember which connection reaches this node */
	if (fd >= 0) {
		if (strncmp(hdr->name, "gelled", 6) != 0)
			node->welled_fd = fd;
		else if (bytes == sizeof(struct message_hdr))
			node->gelled_fd = fd;	/* status message: a running gelled */
	}

	if (vsock) {
		print_debug(LOG_INFO, "recv %5d bytes from node: %16u room: %6s radio: %3d",
				bytes, src_addr, node->room, hdr->src_radio_id);
	} else {
		print_debug(LOG_INFO, "recv %5d bytes from node: %16s room: %6s radio: %3d",
				bytes, inet_ntoa(ip), node->room, hdr->src_radio_id);
	}

	/* check for gelled updates from gelled-ctrl */
	if (strncmp(hdr->name, "gelled", 6) == 0) {

		if (vsock) {
			print_debug(LOG_INFO, "node %16u radio %d is gelled %s",
					src_addr, hdr->src_radio_id, hdr->version);
		} else {
			print_debug(LOG_INFO, "node %16s radio %d is gelled %s",
					inet_ntoa(ip), hdr->src_radio_id, hdr->version);
		}

		/* check for gelled updates from gelled-ctrl */
		if (bytes == sizeof(struct message_hdr)) {
			/* status message */
			if (vsock) {
				print_debug(LOG_INFO, "gelled status received from %16u radio %3d",
						src_addr, hdr->src_radio_id);
			} else {
				print_debug(LOG_INFO, "gelled status received from %16s radio %3d",
						inet_ntoa(ip), hdr->src_radio_id);
			}
			// TODO handle commands
			if (hdr->cmd == WMASTERD_DELETE) {
				remove_node(node->address, node->radio_id);
			}
		} else if (bytes == (sizeof(struct update_2) + sizeof(struct message_hdr))) {
			if (vsock) {
				print_debug(LOG_INFO, "gelled update version 2 received from %16u radio %3d",
						src_addr, hdr->src_radio_id);
			} else {
				print_debug(LOG_INFO, "gelled update version 2 received from %16s radio %3d",
						inet_ntoa(ip), hdr->src_radio_id);
			}
			char *ptr = (char *)buf + sizeof(struct message_hdr);

			update_node_info(node, (struct update_2 *)ptr);
			update_node_location(node, (struct update_2 *)ptr);
		} else {
			if (vsock) {
				print_debug(LOG_INFO, "gelled update version unknown received from %16u radio %3d",
						src_addr, hdr->src_radio_id);
			} else {
				print_debug(LOG_INFO, "gelled update version unknown received from %16s radio %3d",
						inet_ntoa(ip), hdr->src_radio_id);
			}
			return;
		}
		return;
	}

	if (strncmp(hdr->name, "welled", 6) != 0) {
		print_debug(LOG_ERR, "unknown client application");
		return;
	} else if (bytes == sizeof(struct message_hdr)) {
		print_debug(LOG_DEBUG, "received notification");
		if (hdr->cmd == WMASTERD_DELETE) {
			print_debug(LOG_INFO, "radio delete received");
			remove_node(src_addr, radio_id);
		} else if (hdr->cmd == WMASTERD_UPDATE) {
			print_debug(LOG_INFO, "radio update received");
			// TODO handle this
		} else if (hdr->cmd == WMASTERD_ADD) {
			print_debug(LOG_INFO, "radio add received");
			// TODO handle this
		}
		return;
	}

#ifndef _WIN32
	/* send to other wmasterd hosts */
	send_to_hosts(buf, bytes, node->room);
#endif

	/* not a status message or an update, relay */
	relay_to_nodes(buf, bytes, node, 0);
}

/**
 *	@brief main function
 */
int main(int argc, char *argv[])
{
	/* line buffered, so a redirected log keeps the last lines when the
	 * program is killed or _exit()s (which does not flush) */
	setvbuf(stdout, NULL, _IOLBF, 0);

	int opt;
	int cid;
	int port;
	struct timeval tv;
	int ret;
	int long_index;
	int gps;
	fd_set fds;
#ifndef _WIN32
	struct utsname uts_buf;
	int vsock_dev_fd;

	vsock_dev_fd = 0;
#endif

	check_room = 1;
	update_room = 0;
	ret = 0;
	verbose = 0;
	head = 0;
	running = 0;
	esx = 0;
	long_index = 0;
	print_status = 0;
	send_distance = 0;
	broadcast = 0;
	loglevel = -1;
	send_pashr = 0;
	gps = 1;
	vsock = 1;
	port = WMASTERD_PORT;

	static struct option long_options[] = {
		{"help",		no_argument, 0, 'h'},
		{"version",		no_argument, 0, 'V'},
		{"verbose",		no_argument, 0, 'v'},
		{"broadcast",		no_argument, 0, 'b'},
		{"no-check-room",	no_argument, 0, 'r'},
		{"update-room",		no_argument, 0, 'u'},
		{"nogps",		no_argument, 0, 'n'},
		{"distance",		no_argument, 0, 'd'},
		{"pashr",		no_argument, 0, 'P'},
		{"ipv4",		no_argument, 0, 'i'},
		{"port",		required_argument, 0, 'p'},
		{"transport",		required_argument, 0, 't'},
		{"interface",		required_argument, 0, 'I'},
		{"relay-address",	required_argument, 0, 'R'},
		{"debug",		required_argument, 0, 'D'},
		{"cache-file",		required_argument, 0, 'c'}
	};

	while ((opt = getopt_long(argc, argv, "hVvbrundPip:t:I:R:D:c:", long_options,
			&long_index)) != -1) {
		switch (opt) {
		case 'h':
			show_usage(EXIT_SUCCESS);
			break;
		case 'V':
			/* allow help2man to read this */
			setbuf(stdout, NULL);
			printf("wmasterd: version %s\n", VERSION_STR);
			exit(EXIT_SUCCESS);
			break;
		case 'b':
			broadcast = 1;
			break;
		case 'I':
			relay_interface = optarg;
			break;
		case 'R':
			/* an explicit peer, for networks that do not carry broadcast */
			relay_address = optarg;
			broadcast = 1;
			break;
		case 'v':
			verbose = 1;
			break;
		case 'r':
			check_room = 0;
			break;
		case 'u':
			update_room = 1;
			break;
		case 'd':
			send_distance = 1;
			break;
		case 'D':
			loglevel = atoi(optarg);
			if ((loglevel < 0) || (loglevel > 7)) {
				show_usage(EXIT_FAILURE);
			}
			printf("wmasterd: syslog level set to %d\n", loglevel);
			break;
		case 'P':
			send_pashr = 1;
			break;
		case 't':
			if (strcmp(optarg, "stream") == 0) {
				stream = 1;
			} else if (strcmp(optarg, "dgram") == 0) {
				stream = 0;
			} else {
				printf("wmasterd: unknown transport '%s' (use dgram or stream)\n", optarg);
				show_usage(EXIT_FAILURE);
			}
			break;
		case 'n':
			gps = 0;
			break;
		case 'c':
			cache_filename = optarg;
			/* create or open file  for read and write */
			cache = open(cache_filename, O_CREAT|O_RDWR,
				S_IRUSR|S_IWUSR|S_IRGRP|S_IWGRP|S_IROTH);
			/* open file as a stream */
			cache_fp = fdopen(cache, "r+");
			if (!cache_fp) {
				perror("wmasterd: fopen");
				show_usage(EXIT_FAILURE);
			}
			break;
		case 'i':
			vsock = 0;
			break;
		case 'p':
			port = atoi(optarg);
			if (port < 1 || port > 65535) {
				show_usage(EXIT_FAILURE);
			}
			break;
		case '?':
			printf("wmasterd: Error - No such option: `%c'\n\n",
				optopt);
			show_usage(EXIT_FAILURE);
			break;
		}
	}

	if (optind < argc)
		show_usage(EXIT_FAILURE);

#ifdef _WIN32
	WSAStartup(MAKEWORD(1,1), &wsa_data);
	if (broadcast) {
		printf("broadcast not implemented on windows\n");
		show_usage(EXIT_FAILURE);
	}
	if (vsock) {
	/* TODO: use vm_sockets and ioctl to get cid */
		af = VMCISock_GetAFValue();
		cid = VMCISock_GetLocalCID();
	} else {
		af = AF_INET;
	}
#else
	uname(&uts_buf);
	if (strncmp(uts_buf.sysname, "VMkernel", 8) == 0) {
		esx = 1;
	}

	if (loglevel >= 0) {
		openlog("wmasterd", LOG_PID, LOG_USER);
	}

	if (vsock) {
		/* TODO: add check for other hypervisors */
		vsock_dev_fd = open("/dev/vsock", 0);
		if (vsock_dev_fd < 0) {
			sock_error("wmasterd: open");
			print_debug(LOG_ERR, "could not open /dev/vsock");
			_exit(EXIT_FAILURE);
		}
		if (ioctl(vsock_dev_fd, IOCTL_VM_SOCKETS_GET_LOCAL_CID, &cid) < 0) {
			perror("wmasterd: ioctl IOCTL_VM_SOCKETS_GET_LOCAL_CID");
		}
		if (ioctl(vsock_dev_fd, IOCTL_VMCI_SOCKETS_GET_AF_VALUE, &af) < 0) {
			perror("wmasterd: ioctl IOCTL_VMCI_SOCKETS_GET_AF_VALUE");
			af = -1;
		}

		if (af == -1) {
			/* take a guess */
			if (esx)
				af = 53;
			else
				af = 40;
		}
	} else {
		af = AF_INET;
	}

#endif
	print_debug(LOG_NOTICE, "Starting, version %s", VERSION_STR);

	/*Handle kill signals*/
	running = 1;
#ifndef _WIN32
	signal(SIGINT, (void *)signal_handler);
	signal(SIGTERM, (void *)signal_handler);
	signal(SIGQUIT, (void *)signal_handler);
	signal(SIGUSR1, (void *)usr1_handler);
	signal(SIGHUP, SIG_IGN);
#endif

#ifndef _WIN32
	/* work out where to relay frames for other wmasterd hosts (-b) */
	if (broadcast && relay_address) {
		struct in_addr test;

		if (inet_pton(AF_INET, relay_address, &test) != 1) {
			print_debug(LOG_ERR, "error: invalid relay address %s", relay_address);
			return EXIT_FAILURE;
		}
		copy_str(broadcast_addr, relay_address, sizeof(broadcast_addr));
		/* -R may name a broadcast address, which we would hear ourselves */
		relay_is_broadcast = address_is_broadcast(test);
		print_debug(LOG_NOTICE, "relay to %saddress: %s",
				relay_is_broadcast ? "broadcast " : "", broadcast_addr);
	} else if (broadcast) {
		const char *udp_int = relay_interface;
		struct ifreq ifr;
		int fd;

		if (!udp_int)
			udp_int = esx ? "vmk0" : "ens33";

		fd = socket(AF_INET, SOCK_DGRAM, 0);
		if (fd < 0) {
			sock_error("wmasterd: socket");
			return EXIT_FAILURE;
		}
		memset(&ifr, 0, sizeof(ifr));
		/* I want to get an IPv4 IP address */
		ifr.ifr_addr.sa_family = AF_INET;
		copy_str(ifr.ifr_name, udp_int, IFNAMSIZ);

		/* without this check the address below is uninitialized memory */
		if (ioctl(fd, SIOCGIFBRDADDR, &ifr) < 0) {
			sock_error("wmasterd: SIOCGIFBRDADDR");
			print_debug(LOG_ERR,
				"error: no broadcast address for interface %s; use -I <interface> or -R <address>",
				udp_int);
			close(fd);
			return EXIT_FAILURE;
		}
		close(fd);

		copy_str(broadcast_addr,
			inet_ntoa(((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr),
			sizeof(broadcast_addr));

		/* an address added without "brd" has none, and the ioctl then
		 * reports 0.0.0.0 (Proxmox leaves vmbr0 like this) */
		if (strncmp(broadcast_addr, "0.0.0.0", sizeof(broadcast_addr)) == 0) {
			print_debug(LOG_ERR,
				"error: interface %s has no broadcast address; use -R <address>",
				udp_int);
			return EXIT_FAILURE;
		}
		relay_is_broadcast = 1;
		print_debug(LOG_NOTICE, "relay to broadcast address: %s on %s",
				broadcast_addr, udp_int);
	}
#endif

	/* setup client socket for sending to clients */
	send_sockfd = socket(af, stream ? SOCK_STREAM : SOCK_DGRAM, 0);
	if (send_sockfd < 0) {
		sock_error("wmasterd: socket");
		print_debug(LOG_ERR, "error: cannot open SOCK_DGRAM client");
		return EXIT_FAILURE;
	}

	/* TODO: add a udp socket for nmea stream/coordinate input */

	/* create server socket for receving from clients */
	myservfd = socket(af, stream ? SOCK_STREAM : SOCK_DGRAM, 0);
	if (myservfd < 0) {
		sock_error("wmasterd: socket");
		print_debug(LOG_ERR, "error: cannot open SOCK_DGRAM server");
		close(send_sockfd);
		return EXIT_FAILURE;
	}

	if (stream) {
		/* before bind(): a restarted wmasterd must not wait out TIME_WAIT */
		sock_set_int(myservfd, SOL_SOCKET, SO_REUSEADDR, 1);
	}

	/* we can initalize this struct because it never changes */
	if (vsock) {
		memset(&myservaddr_vm, 0, sizeof(myservaddr_vm));
		myservaddr_vm.svm_cid = cid;
		myservaddr_vm.svm_port = htons(port);
		myservaddr_vm.svm_family = af; /* AF_VSOCK */
		ret = bind(myservfd, (struct sockaddr *)&myservaddr_vm,
				sizeof(struct sockaddr));
	} else {
		memset(&myservaddr_in, 0, sizeof(myservaddr_in));
		myservaddr_in.sin_addr.s_addr = INADDR_ANY;
		myservaddr_in.sin_port = htons(port);
		myservaddr_in.sin_family = af; /* AF_INET */
		ret = bind(myservfd, (struct sockaddr *)&myservaddr_in,
				sizeof(struct sockaddr));
	}

	if (ret < 0) {
		sock_error("wmasterd: myservaddr");
		print_debug(LOG_ERR, "error: invalid address");
		close(send_sockfd);
		close(myservfd);
		return EXIT_FAILURE;
	}

	if (stream) {
		conns_init();
		if (listen(myservfd, 64) < 0) {
			sock_error("wmasterd: listen");
			print_debug(LOG_ERR, "error: cannot listen");
			close(send_sockfd);
			close(myservfd);
			return EXIT_FAILURE;
		}
		print_debug(LOG_NOTICE, "using the %s stream transport", vsock ? "vsock" : "tcp");
	}

	if (vsock) {
		print_debug(LOG_INFO, "listening on %u:%d",
				myservaddr_vm.svm_cid,
				port);
	} else {
		print_debug(LOG_INFO, "listening on %s:%d",
				inet_ntoa(myservaddr_in.sin_addr),
				port);
	}
	pthread_mutex_init(&list_mutex, NULL);
	pthread_mutex_init(&file_mutex, NULL);

	if (gps) {
		/* start thread to send nmea */
		ret = pthread_create(&nmea_tid, NULL, produce_nmea, NULL);
		if (ret < 0) {
			sock_error("wmasterd: pthread_create produce_nmea");
			print_debug(LOG_ERR, "pthread_create produce_nmea");
			exit(EXIT_FAILURE);
		}
	}

	/* start thread to read console */
	ret = pthread_create(&console_tid, NULL, read_console, NULL);
	if (ret < 0) {
		sock_error("wmasterd: pthread_create read_console");
		print_debug(LOG_ERR, "error: pthread_create read_console");
		exit(EXIT_FAILURE);
	}


#ifndef _WIN32
	/* start thread to receive from other hosts.
	 * This used to be "esx && broadcast", so on Linux -b sent frames to the
	 * other hosts but never received any: the relay only worked one way. */
	if (broadcast) {
		ret = pthread_create(&hosts_tid, NULL, recv_from_hosts, NULL);
		if (ret < 0) {
			perror("wmasterd: pthread_create recv_from_hosts");
			print_debug(LOG_ERR, "error: pthread_create recv_from_hosts");
			exit(EXIT_FAILURE);
		}
	}
#endif

	/* We wait for incoming msg unless kill signal received */
	while (running) {
		int maxfd = myservfd;

		FD_ZERO(&fds);
		FD_SET(myservfd, &fds);
		if (stream) {
			int i;

			for (i = 0; i < MAX_CONNS; i++) {
				if (conns[i].fd >= 0) {
					FD_SET(conns[i].fd, &fds);
					if (conns[i].fd > maxfd)
						maxfd = conns[i].fd;
				}
			}
		}

		ret = 0;

		/* we need a timer to break us out of the recvfrom function */
		tv.tv_sec = 0; /* seconds */
		tv.tv_usec = 500000; /* microseconds */

		ret = select(maxfd + 1, &fds, NULL, NULL, &tv);
		if (ret < 0) {
			/* timer error */
			continue;
		} else if (ret == 0) {
			/*
			 * timer expired
			 * only check for stale nodes when timer expires
			 * which is after .5 seconds of inactivity. when an
			 * AP is broadcasting, this should never happen.
			 */

			#ifndef _WIN32
			/* block signals while we perform node identification */
			block_signal();
			#endif

			pthread_mutex_lock(&list_mutex);
			clear_inactive_nodes();
			pthread_mutex_unlock(&list_mutex);

			#ifndef _WIN32
			/* unblock signal */
			unblock_signal();
			#endif
		} else {
			/* data recived */

			#ifndef _WIN32
			/* block signals while we perform node identification */
			block_signal();
			#endif

			pthread_mutex_lock(&list_mutex);
			if (stream)
				stream_service(&fds);
			else
				recv_from_welled();
			pthread_mutex_unlock(&list_mutex);

			#ifndef _WIN32
			/* unblock signal */
			unblock_signal();
			#endif
		}

		/* print status is requested by usr1 signal */
		if (print_status) {
			print_debug(LOG_INFO, "status requested");
			pthread_mutex_lock(&list_mutex);
			list_nodes();
			pthread_mutex_unlock(&list_mutex);
			print_status = 0;
		}
	}

	print_debug(LOG_INFO, "Shutting down...");

	pthread_cancel(nmea_tid);
	pthread_join(nmea_tid, NULL);

	pthread_cancel(console_tid);
	pthread_join(console_tid, NULL);

	print_debug(LOG_INFO, "Threads have been cancelled");

	/* cleanup */
	free_list();

	pthread_mutex_destroy(&list_mutex);
	pthread_mutex_destroy(&file_mutex);

	print_debug(LOG_INFO, "Mutices have been destroyed");

	if (cache_fp)
		fclose(cache_fp);

	/* close sockets*/
	close(myservfd);
	#ifndef _WIN32
	close(vsock_dev_fd);
	#endif

	print_debug(LOG_NOTICE, "Exiting");

	return EXIT_SUCCESS;
}

