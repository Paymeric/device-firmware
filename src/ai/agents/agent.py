import asyncio
import json
import os
import sys
import urllib.request

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client

LLM_URL = os.environ.get("LLM_URL", "http://localhost:11434/v1")
LLM_KEY = os.environ.get("LLM_KEY", "ollama")
LLM_MODEL = os.environ.get("LLM_MODEL", "qwen2.5:3b")

MCP_SERVER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mcp", "esp32_mcp.py")

SYSTEM = "You control an ESP32 board with the tools you are given. Use them to answer. Answer in French, briefly."


def chat(messages, tools):
    body = json.dumps({"model": LLM_MODEL, "messages": messages, "tools": tools}).encode()
    req = urllib.request.Request(LLM_URL.rstrip("/") + "/chat/completions", data=body, headers={
        "Content-Type": "application/json",
        "Authorization": "Bearer " + LLM_KEY,
    })
    with urllib.request.urlopen(req, timeout=120) as res:
        return json.loads(res.read())["choices"][0]["message"]


def to_openai(tool):
    schema = getattr(tool, "input_schema", None) or getattr(tool, "inputSchema", None) or {"type": "object", "properties": {}}
    return {"type": "function", "function": {"name": tool.name, "description": tool.description or "", "parameters": schema}}


async def main():
    server = StdioServerParameters(command=sys.executable, args=[MCP_SERVER], env=dict(os.environ))
    async with stdio_client(server) as (read, write):
        async with ClientSession(read, write) as session:
            await session.initialize()
            tools = [to_openai(t) for t in (await session.list_tools()).tools]
            print("tools:", ", ".join(t["function"]["name"] for t in tools))

            messages = [{"role": "system", "content": SYSTEM}]
            while True:
                text = await asyncio.to_thread(input, "\n> ")
                if text.strip() in ("", "exit", "quit"):
                    break
                messages.append({"role": "user", "content": text})

                while True:
                    msg = chat(messages, tools)
                    messages.append(msg)
                    calls = msg.get("tool_calls") or []
                    if not calls:
                        print(msg.get("content"))
                        break
                    for call in calls:
                        name = call["function"]["name"]
                        args = json.loads(call["function"].get("arguments") or "{}")
                        print(f"  [tool] {name} {args}")
                        result = await session.call_tool(name, args)
                        output = "\n".join(c.text for c in result.content if hasattr(c, "text"))
                        messages.append({"role": "tool", "tool_call_id": call["id"], "content": output})


if __name__ == "__main__":
    asyncio.run(main())
