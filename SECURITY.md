# Security

The example bot and the recorder start a Redivivus game server inside their own process. While they run:

- The server listens on `BOT_PORT` (default 4123; 4800 for `scripts/run_recorder.sh`) **on every network interface**. The Redivivus listener cannot be bound to the loopback interface only.
- Any client that sends the fixed join hash used by the example (`0x5eed1234`) and the character name of the run can join the game.

Run them on a trusted machine, or block the port in your firewall. Do not expose the port to the internet.

To report a security problem in this repository's own code, open a GitHub issue without exploit details and ask for a private contact, or use GitHub's private vulnerability reporting if it is enabled. Problems in the engine itself belong to [Redivivus](https://github.com/jaenster/redivivus).
