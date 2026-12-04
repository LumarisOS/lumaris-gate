#include <sys/byteorder.h>
#include <sys/errno.h>
#include <sys/stdint.h>
#include <sys/systm.h>
#include <sys/thread.h>

extern int la_kcopy(const void *, void *, size_t, uintptr_t *);
extern int la_kzero(void *, size_t, uintptr_t *);

typedef struct la_queue_link {
	struct la_queue_link *next;
	struct la_queue_link *prev;
} la_queue_link_t;

void
_insque(caddr_t element, caddr_t predecessor)
{
	la_queue_link_t *link = (void *)element;
	la_queue_link_t *prev = (void *)predecessor;

	link->next = prev->next;
	link->prev = prev;
	prev->next->prev = link;
	prev->next = link;
}

void
_remque(caddr_t element)
{
	la_queue_link_t *link = (void *)element;

	link->next->prev = link->prev;
	link->prev->next = link->next;
}

void
sync_icache(caddr_t addr, uint_t len)
{
	(void) addr;
	(void) len;
	__asm__ volatile ("dbar 0; ibar 0" ::: "memory");
}

void *
memcpy(void *dest, const void *src, size_t size)
{
	uchar_t *out = dest;
	const uchar_t *in = src;

	for (size_t index = 0; index < size; index++)
		out[index] = in[index];
	return (dest);
}

void *
memmove(void *dest, const void *src, size_t size)
{
	uchar_t *out = dest;
	const uchar_t *in = src;

	if ((uintptr_t)out <= (uintptr_t)in ||
	    (uintptr_t)out - (uintptr_t)in >= size)
		return (memcpy(dest, src, size));
	while (size != 0) {
		size--;
		out[size] = in[size];
	}
	return (dest);
}

void
bcopy(const void *src, void *dest, size_t size)
{
	(void) memmove(dest, src, size);
}

void
ovbcopy(const void *src, void *dest, size_t size)
{
	(void) memmove(dest, src, size);
}

int
kcopy(const void *src, void *dst, size_t size)
{
	return (la_kcopy(src, dst, size, &curthread->t_lofault));
}

int
kcopy_nta(const void *src, void *dst, size_t size, int copy_cached)
{
	(void) copy_cached;
	return (kcopy(src, dst, size));
}

int
kzero(void *dst, size_t size)
{
	return (la_kzero(dst, size, &curthread->t_lofault));
}

int
bcmp(const void *first, const void *second, size_t size)
{
	return (memcmp(first, second, size) != 0);
}

int
scanc(size_t length, uchar_t *string, uchar_t *table, uchar_t mask)
{
	while (length != 0 && (table[*string] & mask) == 0) {
		string++;
		length--;
	}
	return (length);
}

int
copystr(const char *src, char *dest, size_t size, size_t *copied)
{
	size_t index = 0;
	int error = ENAMETOOLONG;

	while (index < size) {
		char byte = src[index];

		dest[index++] = byte;
		if (byte == '\0') {
			error = 0;
			break;
		}
	}
	if (copied != NULL)
		*copied = index;
	return (error);
}

uint32_t
htonl(uint32_t value)
{
	return (__builtin_bswap32(value));
}

uint32_t
ntohl(uint32_t value)
{
	return (htonl(value));
}

uint16_t
htons(uint16_t value)
{
	return (__builtin_bswap16(value));
}

uint16_t
ntohs(uint16_t value)
{
	return (htons(value));
}

uint64_t
htonll(uint64_t value)
{
	return (__builtin_bswap64(value));
}

uint64_t
ntohll(uint64_t value)
{
	return (htonll(value));
}

void *
memset(void *dest, int value, size_t size)
{
	uchar_t *out = dest;

	for (size_t index = 0; index < size; index++)
		out[index] = (uchar_t)value;
	return (dest);
}

void
bzero(void *dest, size_t size)
{
	(void) memset(dest, 0, size);
}

size_t
strlen(const char *str)
{
	const char *end = str;

	while (*end != '\0')
		end++;
	return (end - str);
}
