#!/usr/bin/env python3
"""Starts the web app: a shortcut for software/tools/web/serve.py, with the same options.

    python3 serve.py              # then open http://localhost:8000 in Chrome or Edge
    python3 serve.py --help       # every option
"""
import os
import runpy

runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'software', 'tools', 'web', 'serve.py'),
               run_name='__main__')
