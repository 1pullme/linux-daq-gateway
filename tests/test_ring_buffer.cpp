// Unit tests for RingBuffer: FIFO order, wrap-around, full/empty edges.
#include <cstdio>
#include <cstdlib>

#include "ring_buffer.h"

namespace {
int g_failures = 0;

void expect(bool cond, const char* what) {
    if (!cond) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}
}  // namespace

int main() {
    // 1. push/pop keeps FIFO order
    {
        RingBuffer<int> rb(8);
        expect(rb.empty(), "new buffer is empty");
        for (int i = 0; i < 5; ++i) expect(rb.push(i), "push within capacity");
        expect(rb.size() == 5, "size after 5 pushes");

        int v = -1;
        for (int i = 0; i < 5; ++i) {
            expect(rb.pop(v), "pop within size");
            expect(v == i, "FIFO order preserved");
        }
        expect(rb.empty(), "empty after draining");
        expect(!rb.pop(v), "pop on empty buffer fails");
    }

    // 2. full buffer rejects new items
    {
        RingBuffer<int> rb(4);
        for (int i = 0; i < 4; ++i) expect(rb.push(i), "fill to capacity");
        expect(rb.full(), "buffer reports full");
        expect(!rb.push(99), "push on full buffer fails");

        int v = -1;
        expect(rb.pop(v), "pop frees a slot");
        expect(v == 0, "oldest element popped first");
        expect(rb.push(42), "push succeeds after pop");
    }

    // 3. wrap-around across the end of the backing array
    {
        RingBuffer<int> rb(4);
        int next_in = 0;
        for (int round = 0; round < 10; ++round) {
            expect(rb.push(next_in++), "wrap: push");
            expect(rb.push(next_in++), "wrap: push");
            int a = -1, b = -1;
            expect(rb.pop(a) && rb.pop(b), "wrap: pop");
            expect(a == next_in - 2 && b == next_in - 1, "wrap: order after wrap");
        }
    }

    // 4. large volume ordering check
    {
        RingBuffer<long> rb(1024);
        long produced = 0, consumed = 0;
        bool ok = true;
        for (int i = 0; i < 100000; ++i) {
            if (rb.push(produced)) ++produced;
            long v = -1;
            if (rb.pop(v)) {
                if (v != consumed) { ok = false; break; }
                ++consumed;
            }
        }
        expect(ok, "100k elements stay in order");
        expect(consumed > 0, "consumed something");
    }

    if (g_failures == 0) {
        std::printf("all ring buffer tests passed\n");
        return 0;
    }
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
}
