"""camera-guard の管理画面(Streamlit)。

C++の本体が書いたイベント履歴(SQLite)を読んで、表と侵入時の画像を表示する。

起動(プロジェクトの一番上のフォルダで):
    streamlit run dashboard/app.py

.streamlit/config.toml の設定で、このPCの中だけで見られる(同じネットワークの他の人には見えない)。
別のフォルダから起動するなどして、その設定が効いていないときは、何も表示せずに止まる。
"""
from pathlib import Path

import pandas as pd
import streamlit as st

import db

st.set_page_config(page_title="camera-guard", page_icon="📷", layout="wide")

# ---- 公開範囲の確認 ----
# 侵入時の画像には人が映るので、他のPCから見られる状態なら、何も表示しない
if st.get_option("server.address") not in ("localhost", "127.0.0.1", "::1"):
    st.error("この画面が、同じネットワークの他の人から見られる状態なので、表示を止めました。"
             "いったん終了して、プロジェクトの一番上のフォルダで起動し直してください: "
             "streamlit run dashboard/app.py")
    st.stop()

# ---- 側面の設定 ----
default_project = Path(__file__).resolve().parent.parent
st.sidebar.header("設定")
project_dir = Path(st.sidebar.text_input("プロジェクトのフォルダ", str(default_project)))
db_path = st.sidebar.text_input("履歴のデータベース", str(project_dir / "data" / "camera_guard.db"))
refresh_seconds = st.sidebar.slider("自動更新(秒)", 2, 60, 5)
kind_options = ["すべて"] + list(db.KIND_LABELS.keys())
kind_choice = st.sidebar.selectbox("種類で絞り込む", kind_options,
                                   format_func=lambda k: k if k == "すべて" else db.KIND_LABELS[k])
limit = st.sidebar.number_input("表示する件数", min_value=10, max_value=1000, value=100, step=10)
st.sidebar.caption("この画面は、このPCの中だけで見る想定です。侵入時の画像には、人が映ります。")

st.title("camera-guard 管理画面")


def render() -> None:
    if not Path(db_path).is_file():
        st.warning("履歴のデータベースが、まだありません。camera_guard.exe を一度起動してください。")
        return

    # ---- 上の数字 ----
    status = db.camera_status(db_path, db.is_alive(db.heartbeat_path(project_dir)))
    col1, col2, col3 = st.columns(3)
    col1.metric("今日の侵入", db.count_today(db_path, "intrusion"))
    col2.metric("これまでの侵入", db.count_events(db_path, "intrusion"))
    col3.metric("カメラ", {"ok": "つながっている", "lost": "映像なし", "stopped": "本体が停止中",
                          "no_response": "本体が応答なし", "unknown": "未接続・不明"}[status])
    if status == "no_response":
        st.error("本体からの合図が止まっています。監視できていません(クラッシュ、強制終了、固まったなど)。")

    # ---- 履歴の表 ----
    events = db.fetch_events(db_path, int(limit), None if kind_choice == "すべて" else kind_choice)
    st.subheader("履歴")
    if not events:
        st.info("まだ、記録がありません。")
        return
    table = pd.DataFrame([{
        "時刻": e["occurred_at"],
        "種類": db.KIND_LABELS.get(e["kind"], e["kind"]),
        "滞在(秒)": round(e["dwell_seconds"], 1) if e["kind"] == "intrusion" and e["dwell_seconds"] is not None else None,
        "通知": "送信依頼" if e["notified"] else ("-" if e["kind"] == "intrusion" else ""),
        "画像": e["snapshot_path"] or "",
        "詳細": e["detail"] or "",
    } for e in events])
    st.dataframe(table, use_container_width=True, hide_index=True)

    # ---- 最近の侵入の画像 ----
    st.subheader("最近の侵入(画像)")
    shots = [e for e in db.fetch_events(db_path, 50, "intrusion") if e["snapshot_path"]][:6]
    if not shots:
        st.caption("画像つきの侵入は、まだありません。")
        return
    cols = st.columns(3)
    for i, e in enumerate(shots):
        image_path = Path(e["snapshot_path"])
        if not image_path.is_absolute():
            image_path = project_dir / image_path  # 本体は、プロジェクトのフォルダから実行する前提
        with cols[i % 3]:
            if image_path.is_file():
                st.image(str(image_path), caption=e["occurred_at"], use_container_width=True)
            else:
                st.caption(f"{e['occurred_at']}(画像は、保存期間が過ぎて消したか、見つかりません)")


# 一定間隔で、この部分だけを再描画する
st.fragment(run_every=refresh_seconds)(render)()
