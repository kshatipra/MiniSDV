# MiniSDV

A small sensor service in C++17 for Linux, built to learn some ideas from software-defined vehicles: services that send data over the network, and a manager that restarts a service when it fails.

There are three programs:

- `imu_service` reads a motion sensor 100 times per second and sends every sample over UDP. It also sends a heartbeat every 50 ms.
- `health_manager` starts the service and listens to the heartbeat. If the service crashes or hangs, it starts it again.
- `subscriber` receives the samples and reports lost messages and delays.

The sensor is simulated. A real one can replace it by implementing the `ImuSource` interface.

```
imu_service:  sampler thread --> ring buffer --> publisher thread --UDP--> subscriber
              heartbeat thread --UDP--> health_manager --restarts--> imu_service
```

## Build and test

```
sudo apt install build-essential cmake libgtest-dev
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

There are 34 tests. They also run with ThreadSanitizer, which looks for two threads using the same data at the same time:

```
cmake -S . -B build-tsan -DMINISDV_TSAN=ON
cmake --build build-tsan
./build-tsan/minisdv_tests
```

## Try it

```
cd build
./subscriber --duration-s 10 &
./imu_service --duration-s 9
```

Let the service crash or hang after one second:

```
./health_manager --service ./imu_service --restarts 1 --inject "--crash-after-ms 1000"
./health_manager --service ./imu_service --restarts 1 --inject "--hang-after-ms 1000"
```

## Measured

One run each on a cloud Linux machine with a normal kernel. Other machines will give other numbers.

| | |
|---|---|
| Messages lost | 0 of 900 |
| Sample to subscriber, median | 0.11 ms |
| Crash: time without heartbeat | 66 ms |
| Hang: time without heartbeat | 156 ms |

A hang takes longer because the manager waits 150 ms (three missed heartbeats) before it decides that the service is stuck.

## Why it is built like this

- **The ring buffer drops the oldest sample when it is full.** The sampler must never wait, and for a sensor the newest value matters most. Dropped samples are counted.
- **The sampler sleeps until a fixed time, not for a fixed time.** A delay in one round then doesn't move all later rounds.
- **The heartbeat logic gets the time as a parameter.** That way the tests don't need to wait.

## Limits

- The messages use the SOME/IP format, but there is no service discovery. The addresses are fixed.
- All programs run on the same computer.
- If the restarted service also fails before its first heartbeat, the manager keeps waiting and doesn't try again.
- `--rt` asks Linux for real-time priority. That alone doesn't guarantee a maximum delay.
