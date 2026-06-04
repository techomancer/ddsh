# ddsh — double-dash shell

**ddsh** is [dash](http://gondor.apana.org.au/~herbert/dash/) with an LLM wired directly into the command line.
It runs on Linux and IRIX 6.5.

License: BSD-3  
Author: Dominik Behr

---

## What it does

ddsh is a fully functional POSIX shell. It behaves exactly like dash for everything dash understands. The difference is what happens when you type something the shell *doesn't* recognise as a command, builtin, or keyword — instead of printing "command not found", ddsh sends the input to a language model and streams the response back to your terminal.

```
$ what processes are eating the most memory
[ddsh calls run_exec: ps aux --sort=-%mem | head -10]
USER       PID %CPU %MEM    VSZ   RSS COMMAND
root      1234  0.0  8.2 1234567 338944 some_process
...
```

The model has tools to interact with the live shell environment — it can run commands, read and write files, change directory, and inspect environment variables. It sees the actual state of your system, not a hallucinated one.

Passthrough commands are recorded in the conversation context so the model knows what you have been doing:

```
$ cd /etc
$ cat fstab
[fstab contents]
$ what does that last mount option mean
[ddsh answers based on what it just saw]
```

---

## Building

```sh
git clone <repo>
cd ddsh
git submodule update --init

# apply the ddsh hooks patch to dash
cd dash && git apply ../0001-ddsh-hooks-interactive-input-hook-and-ddsh_init-call.patch && cd ..

cd build/linux
make

# or on IRIX 6.5 (MIPSpro 7.4.4):
cd build/irix
smake
```

---

## Configuration

All configuration is done through shell environment variables. Set them in your shell profile or with `export` inside ddsh.

| Variable | Default | Description |
|---|---|---|
| `DDSH_ENDPOINT` | `http://localhost:1234/v1` | OpenAI-compatible API base URL |
| `DDSH_MODEL` | *(server default)* | Model name passed in requests |
| `DDSH_API_KEY` | *(none)* | Bearer token for authenticated endpoints |
| `DDSH_SYSTEM_PROMPT` | *(built-in)* | Override the system prompt |
| `DDSH_CTX_LIMIT` | `200000` | Token limit before context compaction |
| `DDSH_CMD_TOKENS` | `20` | Estimated tokens charged per passthrough command |

ddsh works with any OpenAI-compatible server: [LM Studio](https://lmstudio.ai/), [Ollama](https://ollama.com/), [llama.cpp](https://github.com/ggerganov/llama.cpp) with `--server`, hosted APIs, etc.

---

## Routing

Every line you type is routed by ddsh before being handed to the shell parser:

| Input | Behaviour |
|---|---|
| Known command, builtin, or shell syntax | Passed to dash unchanged |
| Unknown first word | Sent to the LLM |
| `// <message>` | Sent directly to the LLM (bypasses routing) |
| `//command` | Meta-command (see below) |

---

## Meta-commands

Type `//help` to see all meta-commands:

```
//help                      show this help
// <message>                send message directly to LLM
//model [name]              get/set model (DDSH_MODEL)
//endpoint [url]            get/set API endpoint (DDSH_ENDPOINT)
//key <apikey>              set API key (DDSH_API_KEY)
//ctx show                  show context stats
//ctx clear                 clear conversation context
//ctx compact               force context compaction
//ctx dump <file>           dump context JSON to file
//debug on [file]           enable debug log (default: ddsh_debug.log)
//debug off                 disable debug log
```

---

## Context and compaction

ddsh maintains a rolling conversation context. Every passthrough command you run is appended to the context so the model stays oriented. When the context approaches the configured token limit, ddsh automatically compacts it by asking the model to summarise the history, replacing the full log with the summary.

You can also trigger compaction manually with `//ctx compact`, or clear the context entirely with `//ctx clear`.

---

## Tools

The model can use the following tools. Each destructive or ambiguous tool call is audited by a separate LLM query before execution and may prompt for confirmation.

| Tool | Description |
|---|---|
| `run_exec` | Run an external command or pipeline and return output |
| `run_builtin` | Run a shell builtin (cd, export, etc.) |
| `get_env` / `set_env` | Read and write environment variables |
| `read_file` | Read a file, optionally by line range |
| `write_file` | Write a file |
| `str_replace` | Replace a unique string in a file |
| `list_directory` | List directory contents |
| `get_cwd` / `set_cwd` | Get or change working directory |
| `get_system_info` | Report OS, hostname, user, cwd |

---

## Platform notes

**Linux** — built with gcc. Detects distro name from `/etc/lsb-release` or `/etc/os-release` and init system (systemd, openrc, runit) at startup and reports it to the model via `get_system_info`.

**IRIX 6.5** — built with MIPSpro 7.4.4 (`cc -c99`).
