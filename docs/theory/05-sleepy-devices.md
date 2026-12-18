# **Sleepy devices**

## **Why sleep**

A radio that listens all the time costs about as much current as one that transmits. A battery device that keeps its receiver on lasts days; one that keeps it off most of the time can last years. So sleepy devices turn the radio off and wake up only briefly.

This creates a problem: a sleeping device cannot hear anything. The network must hold messages for it and deliver them when it is awake. Sleepy devices are always MTDs ([03](03-roles.md)) and they rely on their parent for this.

## **Indirect transmission**

The **parent** of a sleepy child keeps a queue of messages for it, and sends them only when the child asks (**indirect transmission**). A packet for a sleepy device is therefore not lost; it waits at the parent.

In the other direction there is no problem: the child can wake up and send **whenever it has data**, straight to the parent. Only messages *to* the child are delayed.

Thread has two ways for the child to receive its messages: **polling** and **CSL**.

## **Polling (SED)**

The child wakes up periodically and sends a short **Data Request** to its parent: "do you have anything for me?"

1. The parent acknowledges the request. The ACK says whether a message is waiting.
2. If so, the child keeps the radio on and receives it; if not, it goes back to sleep.

The time between polls is the **poll period** $T_{\text{poll}}$. A message that arrives at the parent just after a poll waits almost the whole period, so the worst-case delay is

$$
t_{\text{latency}} \le T_{\text{poll}}
$$

The drawback is that the child **transmits a poll every period even when nothing is waiting**, and transmitting is costly. The shorter the period, the lower the latency and the higher the power use.

## **CSL (SSED)**

**CSL (Coordinated Sampled Listening)** was added in Thread 1.2. Instead of the child asking, the child and its parent **agree on a schedule**:

- the child wakes at a fixed interval, the **CSL period** $T_{\text{CSL}}$, and listens for a very short moment;
- the child tells the parent the timing of its wake-ups (its phase and period);
- the parent holds the message until the next wake-up and sends it exactly then.

Compared with polling the child **never transmits just to ask**; it only listens briefly. The parent can aim its frame at the window, so latency is still bounded by one period:

$$
t_{\text{latency}} \le T_{\text{CSL}}
$$

Two things are needed to keep the schedule working:

- **Synchronization.** The clocks of both devices drift, so the parent's idea of the child's wake-up time becomes wrong. The window the parent must cover grows with time since the last sync, and the child resynchronizes by sending a frame to the parent from time to time (any frame the child sends does this).
- **A CSL-capable parent.** The parent must keep the schedule and buffer messages for it. Only routers with Thread 1.2 or newer can do this; with an older parent an SSED cannot use CSL.

## **Duty cycle and power**

The **duty cycle** is the part of time the radio is on:

$$
D = \frac{t_{\text{on}}}{T}
$$

and the average current is

$$
I_{\text{avg}} = D \cdot I_{\text{on}} + (1 - D) \cdot I_{\text{sleep}}
$$

Since $I_{\text{on}}$ is thousands of times larger than $I_{\text{sleep}}$, the first term dominates: **power is set by how often and how long the radio is on**. Lowering the poll or CSL rate lowers the power but raises the latency. For example, doubling the period roughly halves $D$ and doubles the worst-case delay.

An SSED can use a short period (low latency) at a much smaller cost than a SED, because its wake-up is only a brief listen and not a transmission followed by a wait for the answer.

## **Child timeout**

The parent cannot keep a child forever if it never hears from it (the child may be switched off or out of range), and it has limited space for children. So every child has a **child timeout**:

- every frame from the child resets the timer, and a sleepy child that sends nothing else must contact its parent in time (with a poll or a **Child Update Request**, an MLE message);
- if the timer runs out, the parent **removes the child** and drops its queued messages.

A child that stops getting answers from its parent assumes the parent is gone and attaches again, to this one or another ([04](04-mle-and-routing.md#what-mle-does)). The timeout must be much longer than the poll or CSL period, or the parent would drop healthy children (OpenThread's default is 240 s).

## **Comparison**

| | MED | SED | SSED |
|---|---|---|---|
| Radio | always on | off, wakes to poll | off, wakes on schedule |
| How it receives | parent sends at once | polls the parent | parent sends at its wake-up |
| Worst-case delay | none | $T_{\text{poll}}$ | $T_{\text{CSL}}$ |
| Power | highest | low | lowest at the same latency |
| Needs a special parent | no | no | yes, CSL-capable |
| Thread version | 1.0 | 1.0 | 1.2 |


## **Sources**

- [Thread Primer](https://openthread.io/guides/thread-primer), OpenThread: Node Roles and Types, Sleepy End Devices.
- [Thread 1.3.0 Features White Paper](https://www.threadgroup.org/Portals/0/documents/support/Thread1.3.0WhitePaper_07192022_3990_1.pdf), Thread Group: low-power operation and CSL.
- [IEEE 802.15.4: Standard for Low-Rate Wireless Networks](https://standards.ieee.org/ieee/802.15.4/7029/), IEEE: indirect transmission (data request) and CSL.
