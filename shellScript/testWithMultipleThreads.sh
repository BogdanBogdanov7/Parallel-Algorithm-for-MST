for threads in 1 2 4 8; do
    echo "=== Testing N = $threads threads ==="
    for run in 1 2 3 4 5; do
        ./build/mst_client 127.0.0.1 9090 200000 2000000 $threads | grep -E "Server algorithm time|Total RTT"
    done
done
