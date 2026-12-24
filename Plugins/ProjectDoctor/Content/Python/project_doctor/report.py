"""検査結果をHTMLとテキストにする。"""
import html

from .sections import ERROR, INFO, WARNING

_CLASS = {ERROR: "e", WARNING: "w", INFO: "i"}


def summary(sections):
    counts = {s: sum(x.count(s) for x in sections) for s in (ERROR, WARNING, INFO)}
    return " / ".join(f"{name} {count}件" for name, count in counts.items())


def to_text(project, sections):
    lines = [f"# Project Doctor: {project}", "", summary(sections)]
    for section in sections:
        lines += ["", f"## {section.title}", "", section.summary]
        lines += [f"- 検査できませんでした: {f}" for f in section.failures]
        for group in section.groups:
            lines += ["", f"### {group.title} (問題 {group.problems}件)", "", group.note, ""]
            lines += [f"- [{r.severity}] `{r.label}`: {r.message}" for r in group.rows]
    return "\n".join(lines) + "\n"


def _group(group):
    rows = "".join(f'<tr class="{_CLASS[r.severity]}"><td>{r.severity}</td><td>{html.escape(r.label)}</td>'
                   f"<td>{html.escape(r.message)}</td></tr>" for r in group.rows)
    count = f"<b>問題 {group.problems}</b>" if group.problems else f"<small>{len(group.rows)}</small>"
    note = html.escape(group.note).replace("\n", "<br>")
    return f"<details><summary>{html.escape(group.title)} {count}</summary><p>{note}</p><table>{rows}</table></details>"


def to_html(project, sections):
    links = "".join(f'<a href="#s{i}">{s.title}<br><small>エラー {s.count(ERROR)} / 警告 {s.count(WARNING)}</small></a>'
                    for i, s in enumerate(sections))
    body = ""
    for i, s in enumerate(sections):
        failures = "".join(f"<li>{html.escape(f)}</li>" for f in s.failures)
        body += (f'<section id="s{i}"><h2>{s.title}</h2><p>{html.escape(s.summary)}</p>'
                 + (f'<p class="f">検査できなかったもの</p><ul>{failures}</ul>' if failures else "")
                 + "".join(map(_group, s.groups)) + "</section>")
    return f"""<!DOCTYPE html>
<html lang="ja"><head><meta charset="utf-8"><title>Project Doctor - {html.escape(project)}</title>
<style>
:root {{ color-scheme: light dark; }}
body {{ font: 15px/1.7 "Yu Gothic UI", "Segoe UI", sans-serif; max-width: 1080px; margin: 32px auto; padding: 0 20px; }}
nav {{ display: flex; flex-wrap: wrap; gap: 12px; margin: 16px 0; }}
nav a {{ flex: 1 1 180px; border: 1px solid #8886; border-radius: 6px; padding: 10px 14px; color: inherit; text-decoration: none; }}
nav a:hover {{ border-color: currentColor; }}
.tools {{ position: sticky; top: 0; background: Canvas; padding: 10px 0; display: flex; gap: 16px; align-items: center; flex-wrap: wrap; }}
input[type=search] {{ flex: 1 1 260px; padding: 8px 10px; font: inherit; }}
h2 {{ margin: 32px 0 0; }}
section {{ scroll-margin-top: 64px; }}
details {{ border-top: 1px solid #8886; padding: 8px 0; }}
summary {{ cursor: pointer; font-size: 16px; overflow-wrap: anywhere; }}
summary b, tr.w td:first-child {{ color: #c98a1b; }} tr.e td:first-child, .f {{ color: #d64545; }}
p {{ margin: 6px 0; overflow-wrap: anywhere; }}
table {{ width: 100%; border-collapse: collapse; table-layout: fixed; }}
td {{ border-top: 1px solid #8883; padding: 6px 12px 6px 0; vertical-align: top; overflow-wrap: anywhere; }}
td:nth-child(1) {{ width: 4em; }} td:nth-child(2) {{ width: 38%; }}
[hidden] {{ display: none !important; }}
</style></head><body>
<h1>Project Doctor: {html.escape(project)}</h1>
<p>{summary(sections)}</p>
<nav>{links}</nav>
<div class="tools"><input id="q" type="search" placeholder="名前や内容で絞り込む" aria-label="絞り込み">
<label><input id="i" type="checkbox"> 情報も表示</label></div>
{body}
<script>
const q = document.getElementById("q"), info = document.getElementById("i");
function update() {{
  const text = q.value.toLowerCase();
  document.querySelectorAll("details").forEach(d => {{
    const inTitle = d.querySelector("summary").textContent.toLowerCase().includes(text);
    let shown = 0;
    d.querySelectorAll("tr").forEach(r => {{
      const ok = (info.checked || r.className !== "i") && (inTitle || r.textContent.toLowerCase().includes(text));
      r.hidden = !ok;
      shown += ok;
    }});
    d.hidden = shown === 0;
    d.open = shown > 0 && text !== "";
  }});
}}
q.addEventListener("input", update);
info.addEventListener("change", update);
update();
</script></body></html>
"""
