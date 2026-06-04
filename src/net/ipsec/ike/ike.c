#if defined(CONFIG_LWIP_IKE_CORE)
#include "machine.h"
#include "ike.h"
#include "common_ipsec.h"
#include "common_ike.h"
#include "spd.h"
#include "spd_conf.h"
#include "xy_tcpip_api.h"
#include "xy_system.h"
#include "lwip/sockets.h"
#include "lwip/errno.h"

#define IKE_THREAD_NAME "ike2"
#define IKE_THREAD_STACKSIZE 0xc00
#define IKE_THREAD_PRIO osPriorityHigh // typically ike thread's priority should be higher than tcpip thread's priority
#define IKE_QUEUE_SIZE 4

osThreadId_t g_ike_handle = NULL;
osMessageQueueId_t ike_msg_q = NULL;

void ike2_service(void *arg)
{
    (void)arg;
    int fd = -1;
    int ret = 0;
    int fail_count;
    void *rcv_msg = NULL;
    ike_msg_t *msg = NULL;
    ipsec_addr_t packet_desc;
    sad_entry_t *sad_entry;
    spd_entry_t *spd_entry;
    struct sockaddr_storage bind_addr;
    struct sockaddr_in remote_sockaddr;
#if LWIP_IPV6
    struct sockaddr_in6 remote_sockaddr6;
#endif
    struct sockaddr *peer_sa = (struct sockaddr *)&remote_sockaddr;
    socklen_t peer_len = sizeof(remote_sockaddr);
    ike_state_e ike_state;
    ike_statem_session_t *session = NULL;
    transition_return_t trans_ret;
    ike_payload_ike_hdr_t *ike_hdr = NULL;
    fd_set readfds;
    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;

    srand(osKernelGetTickCount());

    while (1)
    {
        osMessageQueueGet(ike_msg_q, &rcv_msg, NULL, osWaitForever);
        if (rcv_msg == NULL)
        {
            ipsec_assert(0);
        }
        msg = ((ike_msg_t *)rcv_msg);

        memset(&packet_desc, 0, sizeof(ipsec_addr_t));
        packet_desc.ip_type = msg->ts_ip_type == IKE_IPV4_TYPE ? IPSEC_IPV4_TYPE : IPSEC_IPV6_TYPE;
        packet_desc.peer_addr = msg->peer_addr;
        packet_desc.nextlayer_proto = msg->nextlayer_proto;
        packet_desc.my_port_from = msg->my_port_from;
        packet_desc.my_port_to = msg->my_port_to;
        packet_desc.peer_port_from = msg->peer_port_from;
        packet_desc.peer_port_to = msg->peer_port_to;

        if (msg->ike_operation == IKE_OPERATION_DELETE)
        {
            // TODO: tell peer to delete SAs
            sad_delete_outgoing_entry(&packet_desc);
            sad_delete_incoming_entry(&packet_desc);
            spd_delete_entry_by_addr(&packet_desc);
            xy_free(msg);
            continue;
        }

        sad_entry = sad_get_outgoing_entry(&packet_desc);
        if (sad_entry == NULL)
        {
            spd_entry = spd_get_entry_by_addr(&packet_desc);
            if (spd_entry == NULL)
            {
                spd_entry = create_new_spd_entry(msg->ts_ip_type == IKE_IPV4_TYPE ? 0 : 1, &msg->my_addr, &msg->peer_addr, &msg->peer_addr, msg->nextlayer_proto, msg->my_port_from, msg->my_port_to, msg->peer_port_from, msg->peer_port_to, (const spd_proposal_tuple_t *)msg->child_offer);
                if (spd_entry == NULL)
                {
                    ipsec_assert(0);
                }
            }
        }
        else
        {
            xy_free(msg);
            continue;
        }

        if (msg->ts_ip_type == IKE_IPV4_TYPE)
        {
            fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

            if (fd < 0)
            {
                goto failed;
            }

            memset(&bind_addr, 0, sizeof(bind_addr));
            memset(&remote_sockaddr, 0, sizeof(remote_sockaddr));

            ((struct sockaddr_in *)&bind_addr)->sin_family = AF_INET;
            ((struct sockaddr_in *)&bind_addr)->sin_port = htons(IKE_UDP_PORT);

            if (bind(fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) == -1)
            {
                xy_printf(0, PLATFORM_AP, WARN_LOG, "ike socket bind err:%d %d", errno, fd);
                goto failed;
            }

            remote_sockaddr.sin_family = AF_INET;
            remote_sockaddr.sin_port = htons(IKE_UDP_PORT);
            memcpy(&remote_sockaddr.sin_addr.s_addr, &msg->ike_server_addr, sizeof(remote_sockaddr.sin_addr.s_addr));
            peer_sa = (struct sockaddr *)&remote_sockaddr;
            peer_len = sizeof(remote_sockaddr);
        }
        else
        {
#if LWIP_IPV6
            fd = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);

            if (fd < 0)
            {
                goto failed;
            }

            memset(&bind_addr, 0, sizeof(bind_addr));
            memset(&remote_sockaddr6, 0, sizeof(remote_sockaddr6));

            ((struct sockaddr_in6 *)&bind_addr)->sin6_family = AF_INET6;
            ((struct sockaddr_in6 *)&bind_addr)->sin6_port = htons(IKE_UDP_PORT);

            if (bind(fd, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) == -1)
            {
                xy_printf(0, PLATFORM_AP, WARN_LOG, "ike socket bind err:%d %d", errno, fd);
                goto failed;
            }

            remote_sockaddr6.sin6_family = AF_INET6;
            remote_sockaddr6.sin6_port = htons(IKE_UDP_PORT);
            memcpy(&remote_sockaddr6.sin6_addr, &msg->ike_server_addr, 16);
            peer_sa = (struct sockaddr *)&remote_sockaddr6;
            peer_len = sizeof(remote_sockaddr6);
#else
            goto failed;
#endif
        }

        ike_state = IKE_STATE_NONE;
        if (session)
        {
            ike_statem_delete_session(session);
        }
        session = NULL;

        fail_count = 0;

        while (1)
        {
            if (ike_state == IKE_STATE_AUTH_RECEIVED)
            {
                break;
            }
        again:
            if (fail_count > 30)
            {
                break;
            }
            switch (ike_state)
            {
            case IKE_STATE_NONE:
                if (session)
                {
                    ike_statem_delete_session(session);
                }
                session = ike_statem_setup_initiator_session(&msg->peer_addr, spd_entry);
                session->use_transport_mode = msg->use_transport_mode;
                ike_state = IKE_STATE_INIT;
                break;
            case IKE_STATE_INIT:
                trans_ret = ike_statem_trans_initreq(session);
                if (trans_ret == TRANSITION_FAILURE)
                {
                    ike_state = IKE_STATE_NONE;
                    fail_count++;
                    goto again;
                }
                ret = sendto(fd, session->msg_buf, trans_ret, 0, peer_sa, peer_len);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }
                IKE_STATEM_INCRMYMSGID(session);
                ike_state = IKE_STATE_INIT_SENT;
                break;
            case IKE_STATE_INIT_SENT:
                FD_ZERO(&readfds);
                FD_SET(fd, &readfds);
                ret = select(fd + 1, &readfds, NULL, NULL, &tv);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }
                else if (ret == 0)
                {
                    // we assume select timeouted here
                    fail_count++;
                    goto again;
                }

                ret = recvfrom(fd, session->msg_buf, IKE_BUF_LEN, 0, peer_sa, &peer_len);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }

                ike_hdr = (ike_payload_ike_hdr_t *)session->msg_buf;
                if (ike_statem_parse_sa_init_msg(session, ike_hdr, ret, session->ephemeral_info->ike_proposal_reply) == 0)
                {
                    fail_count++;
                    goto again;
                }
                ike_state = IKE_STATE_INIT_RECEIVED;
                break;
            case IKE_STATE_INIT_RECEIVED:
                trans_ret = ike_statem_trans_authreq(session);
                if (trans_ret == TRANSITION_FAILURE)
                {
                    ike_state = IKE_STATE_NONE;
                    fail_count++;
                    goto again;
                }
                ret = sendto(fd, session->msg_buf, trans_ret, 0, peer_sa, peer_len);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }
                ike_state = IKE_STATE_AUTH_SENT;
                break;
            case IKE_STATE_AUTH_SENT:
                FD_ZERO(&readfds);
                FD_SET(fd, &readfds);
                ret = select(fd + 1, &readfds, NULL, NULL, &tv);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }
                else if (ret == 0)
                {
                    // we assume select timeouted here
                    fail_count++;
                    goto again;
                }

                ret = recvfrom(fd, session->msg_buf, IKE_BUF_LEN, 0, peer_sa, &peer_len);
                if (ret < 0)
                {
                    fail_count++;
                    goto again;
                }

                ike_hdr = (ike_payload_ike_hdr_t *)session->msg_buf;
                if (ike_statem_parse_auth_msg(session, ike_hdr, ret) == STATE_SUCCESS)
                {
                    // Remove stuff that we don't need
                    ike_statem_delete_session(session);
                    session = NULL;
                }
                else
                {
                    fail_count++;
                    goto again;
                }
                ike_state = IKE_STATE_AUTH_RECEIVED;
                break;
            default:
                fail_count++;
                goto again;
            }
        }

        xy_free(msg);
        close(fd);
    }

failed:
    if (fd != -1)
    {
        close(fd);
    }
    if (msg)
    {
        xy_free(msg);
    }
    if (session)
    {
        ike_statem_delete_session(session);
    }
    ipsec_assert(0);
out:
    g_ike_handle = NULL;
    osThreadExit();
}

int send_msg_2_ike(IKE_OPERATION_TYPE ike_operation, int use_transport_mode, int is_child_ipv6, ip_addr_t *ike_server_addr, ip_addr_t *my_addr, ip_addr_t *peer_addr, uint8_t nextlayer_proto, uint16_t my_port_from, uint16_t my_port_to, uint16_t peer_port_from, uint16_t peer_port_to, uint8_t *child_offer)
{
    if (is_child_ipv6)
    {
        if (nextlayer_proto != IP_PROTO_UDP && nextlayer_proto != IP_PROTO_TCP)
        {
            ipsec_assert(0);
        }
    }
    else
    {
        if (nextlayer_proto != IP_PROTO_ICMP && nextlayer_proto != IP_PROTO_UDP && nextlayer_proto != IP_PROTO_TCP)
        {
            ipsec_assert(0);
        }
    }

    if (my_port_from > my_port_to || peer_port_from > peer_port_to)
    {
        ipsec_assert(0);
    }

    ike_msg_t *msg = xy_malloc(sizeof(ike_msg_t));
    memset(msg, 0, sizeof(ike_msg_t));

    msg->ike_operation = ike_operation;
    msg->ts_ip_type = is_child_ipv6 ? IKE_IPV6_TYPE : IKE_IPV4_TYPE;
    msg->use_transport_mode = use_transport_mode;
    memcpy(&msg->ike_server_addr, ike_server_addr, is_child_ipv6 ? sizeof(ip_addr_t) : sizeof(ip4_addr_t));
    memcpy(&msg->peer_addr, peer_addr, is_child_ipv6 ? sizeof(ip_addr_t) : sizeof(ip4_addr_t));
    memcpy(&msg->my_addr, my_addr, is_child_ipv6 ? sizeof(ip_addr_t) : sizeof(ip4_addr_t));
    msg->nextlayer_proto = nextlayer_proto;
    msg->my_port_from = my_port_from;
    msg->my_port_to = my_port_to;
    msg->peer_port_from = peer_port_from;
    msg->peer_port_to = peer_port_to;
    msg->child_offer = child_offer;

    osMessageQueuePut(ike_msg_q, &msg, 0, osWaitForever);

    return 0;
}

void ike_init()
{
    ike_msg_q = osMessageQueueNew(IKE_QUEUE_SIZE, sizeof(void *), NULL);
    ike_statem_init();

    if (g_ike_handle == NULL)
    {
        osThreadAttr_t thread_attr = {0};
        thread_attr.name = IKE_THREAD_NAME;
        thread_attr.stack_size = IKE_THREAD_STACKSIZE;
        thread_attr.priority = IKE_THREAD_PRIO;
        g_ike_handle = osThreadNew((osThreadFunc_t)(ike2_service), NULL, &thread_attr);
    }
}

/** @} */
#endif