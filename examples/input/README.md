# Who owns the next byte?

Run `sh examples/input/check.sh` in the companion root. The [reader tests](reader.ava) use short memory transfers on both hosts. The script builds each program and uses pipes and ordinary files on Linux x86-64.

* [Count frequencies](frequencies.ava) with a 32 KiB arena. Try `7 15 7` and `7 xyz`.
* [Keep the best score](records.ava) from lines such as `name=Arun Sah score=42`. The last literal separator ends the name.
* [Read a file](file.ava) with the same [selection loop](filter.ava) as the [report writer](lines.ava).
* [Rejected cases](errors) show the lifetime of a line and the restrictions on parsed values and errors.

On Linux x86-64, in a fresh directory for reports, try

```sh
./ava build examples/input/lines.ava lines
chmod +x lines
mkdir reports
printf 'WARN café\r\nINFO ready\nWARN 東京' | LINES_PREFIX='WARN ' ./lines reports
cat reports/matches.txt
```

The first invocation prints 2. Repeat it with other input to verify exclusive publication. Each record can carry 4096 bytes before its terminator. The reader consumes an oversized record before reporting the limit. Resume a paused text operation with the same method. Raw `read_exact` reports the prefix already transferred.
