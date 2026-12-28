"""Read the first response while the write end of stdin is still open."""
import subprocess
import selectors

with subprocess.Popen(['./prompt'], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                      bufsize=0) as child, selectors.DefaultSelector() as poll:
    poll.register(child.stdout, selectors.EVENT_READ)
    try:
        child.stdin.write(b'caf\xc3')
        child.stdin.write(b'\xa9\r\n')
        if not poll.select(15):
            raise SystemExit('no reply to a complete line')
        assert child.stdout.readline() == b'caf\xc3\xa9\n'
        child.stdin.write(b'last')
        child.stdin.close()
        assert child.stdout.read() == b'last\n'
        assert child.wait(timeout=15) == 0
    finally:
        if child.poll() is None:
            child.kill()
print('PASS first response before EOF')
