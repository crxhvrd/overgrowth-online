"""Calls the MCP server as an agent does (stdio), from a script of calls:

    python Tools/ogmp/mcp_try.py calls.json     [["launch", {"level": "l_710"}], ["screenshot", {"tag": "a"}], ...]

Prints each answer (pictures: only that there was one) and how long it took; goes on after an error; "quit" always at the end.
"""
import asyncio
import json
import os
import sys
import time

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client


async def main(calls):
    server = StdioServerParameters(command=sys.executable, args=["-X", "utf8", os.path.join(os.path.dirname(os.path.abspath(__file__)), "mcp_server.py")],
                                   env=dict(os.environ))
    async with stdio_client(server) as (r, w), ClientSession(r, w) as s:
        await s.initialize()
        print("tools:", " ".join(t.name for t in (await s.list_tools()).tools), flush=True)
        for tool, args in calls + [["quit", {}]]:
            t = time.time()
            a = await s.call_tool(tool, args)
            text = " ".join(c.text if c.type == "text" else f"<{c.type}>" for c in a.content)
            print(f"{'ERROR ' if a.isError else ''}{tool} {json.dumps(args)[:140]} [{time.time() - t:.2f} s]\n    {' '.join(text.split())[:700]}", flush=True)


asyncio.run(main(json.load(open(sys.argv[1], encoding="utf-8"))))
