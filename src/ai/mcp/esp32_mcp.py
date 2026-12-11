import inspect
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request
from typing import Annotated, Any, Optional

from pydantic import Field

try:
    from mcp.server.mcpserver import MCPServer
except ImportError:
    from mcp.server.fastmcp import FastMCP as MCPServer

ESP32_URL = os.environ.get("ESP32_URL", "http://10.129.56.143").rstrip("/")

mcp = MCPServer("esp32")


def request(method, path, params=None):
    url = ESP32_URL + path
    if params:
        url += "?" + urllib.parse.urlencode(params)
    req = urllib.request.Request(url, method=method, data=b"" if method == "POST" else None)
    try:
        with urllib.request.urlopen(req, timeout=5) as res:
            return json.loads(res.read())
    except urllib.error.HTTPError as e:
        return {"error": e.code, "body": e.read().decode()}
    except Exception as e:
        return {"error": str(e)}


@mcp.tool()
def list_services() -> Any:
    """List all the REST services of the ESP32."""
    return request("GET", "/api")


@mcp.tool()
def call_service(method: str, path: str, params: Optional[dict] = None) -> Any:
    """Call a service of the ESP32 (method GET or POST, path like /api/led/on)."""
    return request(method.upper(), path, params)


TYPES = {"string": str, "integer": int, "number": float, "boolean": bool}


def make_tool(service):
    method = service["method"]
    path = service["path"]

    args = []
    for p in service["params"]:
        t = TYPES.get(p["type"], str)
        desc = p.get("description", "")
        if p.get("required"):
            args.append(inspect.Parameter(p["name"], inspect.Parameter.KEYWORD_ONLY,
                                          annotation=Annotated[t, Field(description=desc)]))
        else:
            args.append(inspect.Parameter(p["name"], inspect.Parameter.KEYWORD_ONLY, default=None,
                                          annotation=Annotated[Optional[t], Field(description=desc)]))

    def tool(**kwargs):
        params = {k: v for k, v in kwargs.items() if v is not None}
        return request(method, path, params)

    name = method.lower() + path.replace("/api", "").replace("/", "_")
    tool.__name__ = name
    tool.__signature__ = inspect.Signature(args, return_annotation=Any)
    tool.__annotations__ = {a.name: a.annotation for a in args}
    tool.__annotations__["return"] = Any

    mcp.add_tool(tool, name=name, description=service["description"])
    return name


def load_services():
    api = request("GET", "/api")
    if "services" not in api:
        print("ESP32 not reachable:", api, file=sys.stderr)
        return []
    return [make_tool(s) for s in api["services"]]


if __name__ == "__main__":
    tools = load_services()
    if "--test" in sys.argv:
        print("tools:", tools)
        print(request("GET", "/api/core/status"))
    else:
        mcp.run()
