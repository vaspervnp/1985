/* Server sockets of the emulated M4: C_NETBIND, C_NETLISTEN, C_NETACCEPT. */
#define _GNU_SOURCE
#include "compat_win.h"
#include "m4.h"
#include <assert.h>
#include <string.h>
#include <unistd.h>

int cpc_frame_count;
void leds_ping_m4_disk(void) {}
void leds_ping_m4_net(void) {}
static M4 board;
static Mem memory;

static const u8 *command(u16 cmd, const void *args, size_t len) {
    m4_dataport_write(&board, (u8)(len+2));
    m4_dataport_write(&board, (u8)cmd);
    m4_dataport_write(&board, cmd>>8);
    for (size_t i=0;i<len;i++) m4_dataport_write(&board, ((const u8 *)args)[i]);
    m4_ackport_write(&board, &memory);
    assert(board.bus_mem[1]==(u8)cmd && board.bus_mem[2]==cmd>>8);
    return board.bus_mem+3;
}

static int client(u16 port) {
    int c = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET; sa.sin_port = htons(port);
    sa.sin_addr.s_addr = htonl(0x7F000001);
    assert(connect(c, (struct sockaddr *)&sa, sizeof(sa)) == 0);
    return c;
}

int main(void) {
    m4_init(&board, "");
    const u16 port = 46123;
    for (int round = 0; round < 2; round++) {       /* the port can be bound again */
        const u8 *p = command(0x4331, NULL, 0);
        u8 s = p[0]; assert(s >= 1 && s < M4_NSOCKS);
        u8 bind_args[7] = { s, 0, 0, 0, 0, (u8)port, port >> 8 };
        p = command(0x4338, bind_args, 7); assert(p[0] == 0);
        p = command(0x4339, &s, 1); assert(p[0] == 0);
        p = command(0x433A, &s, 1); assert(p[0] == 0);
        assert(board.sockets[s].status == 4);
        m4_tick(&board);
        assert(board.sockets[s].status == 4);       /* nobody yet */
        int c = client(port);
        for (int i = 0; i < 100 && board.sockets[s].status == 4; i++) { usleep(1000); m4_tick(&board); }
        assert(board.sockets[s].status == 0);
        assert(board.sockets[s].peer_ip[0] == 1 && board.sockets[s].peer_ip[3] == 127);
        /* the socket is now the connection: data both ways */
        assert(send(c, "ping", 4, 0) == 4);
        for (int i = 0; i < 100 && board.sockets[s].rx_count < 4; i++) { usleep(1000); m4_tick(&board); }
        u8 recv_args[3] = { s, 16, 0 };
        p = command(0x4335, recv_args, 3);
        assert(p[0] == 0 && p[1] == 4 && !memcmp(p + 3, "ping", 4));
        u8 send_args[7] = { s, 4, 0, 'p', 'o', 'n', 'g' };
        p = command(0x4334, send_args, 7); assert(p[0] == 0);
        char buf[8] = {0};
        assert(recv(c, buf, sizeof(buf), 0) == 4 && !memcmp(buf, "pong", 4));
        close(c);
        for (int i = 0; i < 100 && board.sockets[s].status != 3; i++) { usleep(1000); m4_tick(&board); }
        assert(board.sockets[s].status == 3);
        p = command(0x4333, &s, 1);
    }
    /* a name looked up while one socket waits in accept: socket 0 keeps
     * the lookup's answer (the single open socket's status was copied over
     * it, and linpk beside hellendb said "host not found") */
    {
        const u8 *q = command(0x4331, NULL, 0);
        u8 s = q[0];
        u8 bind_args[7] = { s, 0, 0, 0, 0, (u8)46125, 46125 >> 8 };
        assert(command(0x4338, bind_args, 7)[0] == 0);
        assert(command(0x4339, &s, 1)[0] == 0);
        assert(command(0x433A, &s, 1)[0] == 0);
        command(0x4336, "localhost", 10);
        m4_tick(&board);
        assert(board.sock_mem[0] == 0);
        assert(board.sock_mem[4] == 1 && board.sock_mem[7] == 127);
        assert(board.sock_mem[s * 16] == 4);
        command(0x4333, &s, 1);
    }
    /* binding a port in use fails */
    int busy = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET; sa.sin_port = htons(46124);
    assert(bind(busy, (struct sockaddr *)&sa, sizeof(sa)) == 0 && listen(busy, 1) == 0);
    const u8 *p = command(0x4331, NULL, 0);
    u8 s = p[0];
    u8 bind_args[7] = { s, 0, 0, 0, 0, (u8)46124, 46124 >> 8 };
    p = command(0x4338, bind_args, 7); assert(p[0] == 0xFF);
    command(0x4333, &s, 1);
    close(busy);
    return 0;
}
