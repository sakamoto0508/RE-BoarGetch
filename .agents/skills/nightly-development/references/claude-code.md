# Claude Code

プロジェクトの .claude/skills/nightly-development/ から正本ディレクトリを参照し、/nightly-development Plan で呼ぶ。入口の SKILL.md からリポジトリ内の正本を相対参照する。制作規則・レビュー基準・テンプレートは正本だけで管理する。

委任可能ならメインセッションから Agent で制作には general-purpose、読取レビューには必要資料を読める Explore 等を別々に起動する。既存の .claude/agents/ 定義を使う場合も権限と実際の利用ツールを確認する。子が Skill や MCP を継承すると仮定せず、該当基準と対象資料を明示して渡す。独自定義の追加や permission mode の緩和は不要。
