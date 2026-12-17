// Observation only: nothing here drops traffic. Enforcement is done by nftables.
#include <linux/bpf.h>
#include <linux/in.h>
#include <bpf/bpf_helpers.h>
#include <bpf/bpf_tracing.h>
#include <bpf/bpf_core_read.h>
#include <bpf/bpf_endian.h>

char LICENSE[] SEC("license") = "GPL";

struct sock;
// Only the fields that are read; offsets are relocated from the kernel's BTF.
struct kernfs_node { const char *name; } __attribute__((preserve_access_index));
struct cgroup { struct kernfs_node *kn; } __attribute__((preserve_access_index));
struct css_set { struct cgroup *dfl_cgrp; } __attribute__((preserve_access_index));
struct task_struct { struct css_set *cgroups; } __attribute__((preserve_access_index));

// leaf is the name of the cgroup, kept so that a short lived service is still
// identified after it is gone.
struct owner { __u64 cgroup; __u32 tgid; char comm[16]; __u32 pad; char leaf[128]; };
struct flow  { __u64 cookie; __u8 daddr[16]; __u16 dport; __u16 sport; __u8 family; __u8 proto; __u16 pad; };
struct dns   { __u8 saddr[16]; __u8 family; __u8 pad; __u16 len; __u8 data[2048]; };

struct { __uint(type, BPF_MAP_TYPE_LRU_HASH); __uint(max_entries, 16384);
         __type(key, __u64); __type(value, struct owner); } owners SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_LRU_HASH); __uint(max_entries, 16384);
         __type(key, struct flow); __type(value, __u64); } flows SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_RINGBUF); __uint(max_entries, 1 << 18); } answers SEC(".maps");
// Process ids of new senders, so their binary is read while they still run.
struct { __uint(type, BPF_MAP_TYPE_RINGBUF); __uint(max_entries, 1 << 16); } senders SEC(".maps");
// Payload sent by all sockets since the last notice. Every SURGE_STEP bytes the
// agent is woken, so it does not wait for its next periodic look.
#define SURGE_STEP (256 * 1024)
struct { __uint(type, BPF_MAP_TYPE_ARRAY); __uint(max_entries, 1);
         __type(key, __u32); __type(value, __u64); } unnoticed SEC(".maps");
struct { __uint(type, BPF_MAP_TYPE_RINGBUF); __uint(max_entries, 1 << 12); } surges SEC(".maps");

static __always_inline void remember(struct sock *sk)
{
	__u64 cookie = bpf_get_socket_cookie(sk);
	struct owner o = { .cgroup = bpf_get_current_cgroup_id(), .tgid = bpf_get_current_pid_tgid() >> 32 };
	bpf_get_current_comm(o.comm, sizeof(o.comm));
	struct owner *old = bpf_map_lookup_elem(&owners, &cookie);
	if (old && old->tgid == o.tgid)
		return;
	struct task_struct *task = (void *)bpf_get_current_task();
	const char *name = BPF_CORE_READ(task, cgroups, dfl_cgrp, kn, name);
	bpf_probe_read_kernel_str(o.leaf, sizeof(o.leaf), name);
	bpf_ringbuf_output(&senders, &o.tgid, sizeof(o.tgid), 0);
	bpf_map_update_elem(&owners, &cookie, &o, BPF_ANY);
}

SEC("fentry/tcp_sendmsg")   int BPF_PROG(tcp_send, struct sock *sk)  { remember(sk); return 0; }
SEC("fentry/udp_sendmsg")   int BPF_PROG(udp_send, struct sock *sk)  { remember(sk); return 0; }
SEC("fentry/udpv6_sendmsg") int BPF_PROG(udp6_send, struct sock *sk) { remember(sk); return 0; }

// ip_header reads family, protocol and one address; returns the L4 offset or 0.
static __always_inline __u32 ip_header(struct __sk_buff *skb, __u8 *family, __u8 *proto, __u8 *addr, int source)
{
	__u8 first = 0;
	if (bpf_skb_load_bytes(skb, 0, &first, 1))
		return 0;
	if (first >> 4 == 4) {
		*family = 4;
		bpf_skb_load_bytes(skb, 9, proto, 1);
		bpf_skb_load_bytes(skb, source ? 12 : 16, addr, 4);
		return (first & 0x0f) * 4;
	}
	if (first >> 4 == 6) {
		*family = 6;
		bpf_skb_load_bytes(skb, 6, proto, 1); // extension headers are not walked
		bpf_skb_load_bytes(skb, source ? 8 : 24, addr, 16);
		return 40;
	}
	return 0;
}

SEC("cgroup_skb/egress")
int count_egress(struct __sk_buff *skb)
{
	struct flow f = { .cookie = bpf_get_socket_cookie(skb) };
	__u32 l4 = ip_header(skb, &f.family, &f.proto, f.daddr, 0);
	if (!l4)
		return 1;
	// Payload only, so that acknowledgements of a download do not count.
	__u32 head = l4;
	if (f.proto == IPPROTO_TCP || f.proto == IPPROTO_UDP) {
		__u16 ports[2] = {};
		bpf_skb_load_bytes(skb, l4, ports, 4);
		f.sport = bpf_ntohs(ports[0]);
		f.dport = bpf_ntohs(ports[1]);
		if (f.proto == IPPROTO_UDP) {
			head += 8;
		} else {
			__u8 offset = 0;
			bpf_skb_load_bytes(skb, l4 + 12, &offset, 1);
			head += (offset >> 4) * 4;
		}
	}
	if (skb->len <= head)
		return 1;
	__u64 len = skb->len - head, *total = bpf_map_lookup_elem(&flows, &f);
	if (total)
		__sync_fetch_and_add(total, len);
	else
		bpf_map_update_elem(&flows, &f, &len, BPF_ANY);

	__u32 zero = 0;
	__u64 *sum = bpf_map_lookup_elem(&unnoticed, &zero);
	if (sum) {
		__sync_fetch_and_add(sum, len);
		if (*sum >= SURGE_STEP) {
			*sum = 0; // a lost update only delays the next notice
			__u8 one = 1;
			bpf_ringbuf_output(&surges, &one, sizeof(one), 0);
		}
	}
	return 1;
}

// DNS answers give destinations their names.
SEC("cgroup_skb/ingress")
int copy_dns(struct __sk_buff *skb)
{
	__u8 family = 0, proto = 0, saddr[16] = {};
	__u32 l4 = ip_header(skb, &family, &proto, saddr, 1);
	__u16 sport = 0;
	if (!l4 || proto != IPPROTO_UDP || bpf_skb_load_bytes(skb, l4, &sport, 2) || sport != bpf_htons(53))
		return 1;
	__u32 offset = l4 + 8;
	if (skb->len <= offset)
		return 1;
	__u32 len = (skb->len - offset) & 2047;
	if (len == 0)
		return 1;
	struct dns *d = bpf_ringbuf_reserve(&answers, sizeof(*d), 0);
	if (!d)
		return 1;
	__builtin_memcpy(d->saddr, saddr, sizeof(saddr));
	d->family = family;
	d->len = len;
	if (bpf_skb_load_bytes(skb, offset, d->data, len))
		bpf_ringbuf_discard(d, 0);
	else
		bpf_ringbuf_submit(d, 0);
	return 1;
}
