# Sample script for the SagamiOS Python subset.
# Copy it to /tmp (or recreate it with echo) and run: python /tmp/hello.py
import math
import sys

print("hello from", sys.argv[0], "on", sys.platform)

total = sum(range(1, 101))
print("sum 1..100 =", total)


def fib(n):
    return n if n < 2 else fib(n - 1) + fib(n - 2)


print("fib:", [fib(i) for i in range(10)])

words = "sagami os python".split()
print([word.upper() for word in words])

counts = {}
for ch in "banana":
    counts[ch] = counts.get(ch, 0) + 1
print("banana letters:", counts)

for i in range(5):
    if i % 2 == 0:
        print(i, "is even, sqrt =", round(math.sqrt(i), 3))

with open("/tmp/hello-output.txt", "w") as f:
    f.write("written by python\n")
with open("/tmp/hello-output.txt") as f:
    print("file says:", f.read().strip())
