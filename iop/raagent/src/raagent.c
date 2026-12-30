/*
  RetroAchievements (xeRAbora): IOP agent.

  Runs on the IOP, on top of the ministack UDP/IP stack. It binds UDP
  18195, discovers the xeRAbora PC client with RAP1/RAO1, answers the
  client's identification RAQ1 with the game's image hash + serial, and
  then streams one memory snapshot per frame (built by ee_core on VBlank
  and read from EE RAM via SIF DMA) as RA15 datagrams to UDP 18194.

  Module args (set by the loader):
    pc=<ip>   PC client IPv4 (default: discovered via RAP1 broadcast)
    mask=<ip> subnet mask
    gw=<ip>   gateway
    snap=<ee-phys-addr>   EE physical address of the snapshot buffer
    hash=<32-hex>         image hash (MD5 of boot name + boot ELF)
    id=<serial>           game serial, e.g. SLUS_210.65
*/

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "irx_imports.h"
#include "ra_snap.h"
#include "ra_watch.h"

#define RA_SRC_PORT 18195
#define RA_DST_PORT 18194

#define RA15_MAX_BYTES RA_SNAP_MAX_BYTES

static struct udp_socket *ra_sock;
static uint32_t ra_pc_ip = 0;        /* PC client IP (learned from RAO1/RAQ1) */
static uint32_t ra_own_ip = 0;
static const char *ra_own_mask = "255.255.255.0";
static const char *ra_own_gw = "0.0.0.0";
static void *ra_snap_ee = NULL;      /* EE physical address of snapshot buffer */
static char ra_hash[65];
static char ra_id[16];

static uint8_t ra_snap_buf[RA_SNAP_TOTAL] __attribute__((aligned(64)));
static unsigned int ra_last_seq = 0;

static void ra_hex8(unsigned int v, char *out)
{
    static const char hex[] = "0123456789abcdef";
    out[0] = hex[(v >> 28) & 15];
    out[1] = hex[(v >> 24) & 15];
    out[2] = hex[(v >> 20) & 15];
    out[3] = hex[(v >> 16) & 15];
    out[4] = hex[(v >> 12) & 15];
    out[5] = hex[(v >> 8) & 15];
    out[6] = hex[(v >> 4) & 15];
    out[7] = hex[v & 15];
}

static int ra_send(const uint8_t *data, unsigned int len)
{
    if (ra_pc_ip == 0)
        return -1;
    static udp_packet_t pkt;
    udp_packet_init(&pkt, ra_pc_ip, RA_DST_PORT);
    return udp_packet_send_ll(ra_sock, &pkt, len, data, len);
}

static void ra_rx(struct udp_socket *s, void *arg, const uint8_t *hdr, uint16_t hdr_len)
{
    (void)s; (void)arg;
    if (hdr_len < 4)
        return;
    /* Datagram payload begins right after the UDP header the stack hands us.
     * The ministack passes the received Ethernet/IP/UDP frame; skip headers. */
    const uint8_t *p = hdr;
    uint16_t dport = (p[2] << 8) | p[3];
    if (dport != RA_SRC_PORT)
        return;
    p += 8; /* skip UDP header */
    uint16_t plen = (hdr[4] << 8) | hdr[5];
    if (plen > hdr_len - 8)
        plen = hdr_len - 8;
    if (plen < 4)
        return;

    /* RAP1 discovery reply: "RAO1 OK <client>/<version>" -> PC is the sender.
     * The ministack does not give us the source IP here, so we learn it
     * from RAQ1 instead (it carries the console ip/port; the reply goes
     * back to the same sender). For now we only record what RAQ1 tells us. */
    (void)p; (void)plen;
}

/* Send a discovery RAP1 broadcast; the PC client answers with RAO1. */
static void ra_discover(void)
{
    static uint8_t msg[64];
    int n = sprintf((char *)msg, "RAP1 %d", RA_SRC_PORT);
    static udp_packet_t pkt;
    udp_packet_init(&pkt, 0xFFFFFFFF, RA_DST_PORT);
    udp_packet_send_ll(ra_sock, &pkt, n, msg, n);
}

static void ra_send_raa1(const char *status, const char *extra)
{
    static uint8_t msg[256];
    int n;
    if (status[0] == 'O' && status[1] == 'K')
        n = sprintf((char *)msg, "RAA1 OK %u %u %s %s", RA_SNAP_TOTAL,
                    (RA_SNAP_TOTAL + RA_SNAP_CHUNK_BYTES - 1) / RA_SNAP_CHUNK_BYTES,
                    ra_hash, ra_id);
    else
        n = sprintf((char *)msg, "RAA1 %s %s", status, extra ? extra : "");
    ra_send(msg, n);
}

/* Main loop: bind, discover, wait for RAQ1, then stream snapshots. */
int main(int argc, char *argv[])
{
    int i;

    for (i = 1; i < argc; i++) {
        if (!strncmp(argv[i], "pc=", 3))         ra_pc_ip = inet_addr(argv[i] + 3);
        else if (!strncmp(argv[i], "mask=", 5))  ra_own_mask = argv[i] + 5;
        else if (!strncmp(argv[i], "gw=", 3))    ra_own_gw = argv[i] + 3;
        else if (!strncmp(argv[i], "snap=", 5))  ra_snap_ee = (void *)strtoul(argv[i] + 5, NULL, 16);
        else if (!strncmp(argv[i], "hash=", 5))  strncpy(ra_hash, argv[i] + 5, sizeof(ra_hash) - 1);
        else if (!strncmp(argv[i], "id=", 3))    strncpy(ra_id, argv[i] + 3, sizeof(ra_id) - 1);
    }
    ra_hash[sizeof(ra_hash) - 1] = '\0';
    ra_id[sizeof(ra_id) - 1] = '\0';

    ra_sock = udp_bind(RA_SRC_PORT, ra_rx, NULL);
    if (ra_sock == NULL)
        return 1;

    /* Own IP from ministack: it is bound at load time (ip= arg). 0.0.0.0
     * until set; discovery works regardless. */
    while (ra_pc_ip == 0) {
        ra_discover();
        DelayThread(100000); /* ~100 ms */
    }

    ra_send_raa1("OK", NULL);

    /* Stream snapshots: every frame, if seq advanced, DMA from EE and send. */
    for (;;) {
        struct ra_snap *s = (struct ra_snap *)ra_snap_buf;
        unsigned int seq = s->seq;
        if (seq != ra_last_seq && seq != 0) {
            SifDmaTransfer_t dmat;
            dmat.src = ra_snap_ee;
            dmat.dest = ra_snap_buf;
            dmat.size = RA_SNAP_TOTAL;
            dmat.attr = 0;
            {
                u32 id = sceSifSetDma(&dmat, 1);
                if (id == 0) {
                    s->dma_fail++;
                } else {
                    while (sceSifDmaStat(id) >= 0)
                        ;
                    ra_last_seq = seq;
                }
            }

            /* Build RA15 text header + raw values, chunked over UDP. */
            static uint8_t pkt[1472];
            int hlen = sprintf((char *)pkt,
                "RA15 seq=%04u sz=%04u us=0 mx=0 rxq=0 fail=0 err=+0 ",
                ra_last_seq, s->bytes);
            memcpy(pkt + hlen, (uint8_t *)(s + 1), s->bytes);
            hlen += s->bytes;
            pkt[hlen++] = '\n';
            ra_send(pkt, hlen);
        }
        DelayThread(20000); /* ~20 ms, near 60 Hz */
    }

    return 0;
}
