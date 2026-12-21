#!/usr/bin/env python3
"""Addestra da zero il mini modello di photoHelper sul dataset del motore a regole.

Il modello è un piccolo Llama (circa 6 milioni di parametri) con un tokenizer SentencePiece
addestrato sulle stesse scene: impara a passare dalla descrizione della scena alle impostazioni.
Gira anche solo su CPU (circa un'ora con 4 core); con una GPU NVIDIA bastano pochi minuti.

Uso:
    photohelper_dataset 50000 1 > dataset.jsonl
    photohelper_dataset 400 999 > valutazione.jsonl
    python train_tiny.py dataset.jsonl --eval valutazione.jsonl --out modello_hf
    python <llama.cpp>/convert_hf_to_gguf.py modello_hf --outtype q8_0 --outfile photohelper-mini.gguf

Requisiti: pip install torch transformers sentencepiece safetensors
"""
import argparse
import json
import math
import os
import random
import re
import time

import sentencepiece as spm
import torch
from transformers import LlamaConfig, LlamaForCausalLM, LlamaTokenizer

# I marcatori <scena>, <impostazioni>, <fine> restano testo normale: così llama.cpp li divide in
# token esattamente come SentencePiece in addestramento.


def load(path):
    with open(path, encoding="utf-8") as f:
        return [json.loads(line) for line in f if line.strip()]


def train_tokenizer(rows, out_dir, vocab):
    text_path = os.path.join(out_dir, "testo.txt")
    with open(text_path, "w", encoding="utf-8") as f:
        for r in rows:
            # Una riga per riga del testo: SentencePiece lavora a frasi.
            for line in (r["prompt"] + r["risposta"]).split("\n"):
                if line:
                    f.write(line + "\n")
    prefix = os.path.join(out_dir, "tokenizer")
    spm.SentencePieceTrainer.train(
        input=text_path, model_prefix=prefix, vocab_size=vocab, model_type="bpe",
        character_coverage=1.0, byte_fallback=True, split_digits=False,
        normalization_rule_name="identity", remove_extra_whitespaces=False,
        unk_id=0, bos_id=1, eos_id=2, pad_id=-1,
        input_sentence_size=200000, shuffle_input_sentence=True)
    os.remove(text_path)
    return prefix + ".model"


def encode_rows(sp, rows, max_len):
    data = []
    for r in rows:
        p = [sp.bos_id()] + sp.encode(r["prompt"])
        a = sp.encode(r["risposta"]) + [sp.eos_id()]
        ids = (p + a)[:max_len]
        labels = ([-100] * len(p) + a)[:max_len]
        data.append((ids, labels))
    return data


def batches(data, size, shuffle):
    idx = list(range(len(data)))
    if shuffle:
        random.shuffle(idx)
    for i in range(0, len(idx), size):
        chunk = [data[j] for j in idx[i:i + size]]
        n = max(len(c[0]) for c in chunk)
        ids = torch.zeros(len(chunk), n, dtype=torch.long)
        lab = torch.full((len(chunk), n), -100, dtype=torch.long)
        att = torch.zeros(len(chunk), n, dtype=torch.long)
        for k, (a, b) in enumerate(chunk):
            ids[k, :len(a)] = torch.tensor(a)
            lab[k, :len(b)] = torch.tensor(b)
            att[k, :len(a)] = 1
        yield ids, lab, att


def parse(text):
    m = re.search(r"Diaframma f/([\d.]+) \| Tempo (1/)?([\d.]+)\"? \| ISO (\d+)", text)
    if not m:
        return None
    n = float(m.group(1))
    t = 1 / float(m.group(3)) if m.group(2) else float(m.group(3))
    return n, t, int(m.group(4))


def evaluate(model, sp, rows, device, limit=200):
    model.eval()
    ok = 0
    errs = []
    exact = 0
    with torch.no_grad():
        for r in rows[:limit]:
            ids = torch.tensor([[sp.bos_id()] + sp.encode(r["prompt"])], device=device)
            out = model.generate(ids, max_new_tokens=80, do_sample=False, eos_token_id=sp.eos_id(), pad_token_id=sp.eos_id())
            text = sp.decode(out[0, ids.shape[1]:].tolist())
            got, want = parse(text), parse(r["risposta"])
            if got and want:
                ok += 1
                ev = lambda s: math.log2(s[0] ** 2 / s[1]) - math.log2(s[2] / 100)
                errs.append(abs(ev(got) - ev(want)))
                exact += got == want
    model.train()
    n = max(1, min(limit, len(rows)))
    mean = sum(errs) / len(errs) if errs else float("nan")
    within = sum(e <= 0.5 for e in errs) / n
    return ok / n, exact / n, mean, within


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dataset")
    ap.add_argument("--eval")
    ap.add_argument("--out", default="modello_hf")
    ap.add_argument("--vocab", type=int, default=3000)
    ap.add_argument("--dim", type=int, default=256)
    ap.add_argument("--layers", type=int, default=6)
    ap.add_argument("--epochs", type=float, default=2.0)
    ap.add_argument("--batch", type=int, default=32)
    ap.add_argument("--lr", type=float, default=1.5e-3)
    ap.add_argument("--max-len", type=int, default=384)
    ap.add_argument("--threads", type=int, default=0)
    args = ap.parse_args()

    random.seed(1)
    torch.manual_seed(1)
    if args.threads:
        torch.set_num_threads(args.threads)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    os.makedirs(args.out, exist_ok=True)
    rows = load(args.dataset)
    eval_rows = load(args.eval) if args.eval else rows[-200:]
    sp_path = train_tokenizer(rows, args.out, args.vocab)
    sp = spm.SentencePieceProcessor(model_file=sp_path)
    data = encode_rows(sp, rows, args.max_len)
    print(f"{len(data)} esempi, lunghezza media {sum(len(d[0]) for d in data) / len(data):.0f} token", flush=True)

    cfg = LlamaConfig(vocab_size=sp.get_piece_size(), hidden_size=args.dim, intermediate_size=args.dim * 3,
                      num_hidden_layers=args.layers, num_attention_heads=8, num_key_value_heads=8,
                      max_position_embeddings=512, rms_norm_eps=1e-5, rope_theta=10000.0,
                      bos_token_id=sp.bos_id(), eos_token_id=sp.eos_id(), tie_word_embeddings=False)
    model = LlamaForCausalLM(cfg).to(device)
    print(f"Parametri: {sum(p.numel() for p in model.parameters()) / 1e6:.1f} M, dispositivo {device}", flush=True)
    opt = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=0.05, betas=(0.9, 0.98))
    steps = int(math.ceil(len(data) / args.batch) * args.epochs)
    warm = max(50, steps // 50)
    sched = torch.optim.lr_scheduler.LambdaLR(
        opt, lambda s: min(1.0, (s + 1) / warm) * (0.1 + 0.9 * 0.5 * (1 + math.cos(math.pi * min(1.0, s / steps)))))
    step, t0 = 0, time.time()
    model.train()
    while step < steps:
        for ids, lab, att in batches(data, args.batch, True):
            ids, lab, att = ids.to(device), lab.to(device), att.to(device)
            loss = model(input_ids=ids, attention_mask=att, labels=lab).loss
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step()
            sched.step()
            opt.zero_grad(set_to_none=True)
            step += 1
            if step % 100 == 0:
                print(f"passo {step}/{steps}  loss {loss.item():.4f}  {time.time() - t0:.0f} s", flush=True)
            if step % 1000 == 0 or step == steps:
                print("valutazione (risposte leggibili, identiche, errore medio EV, entro 0.5 EV):",
                      evaluate(model, sp, eval_rows, device, 100), flush=True)
            if step >= steps:
                break

    model.save_pretrained(args.out, safe_serialization=True)
    tok = LlamaTokenizer(vocab_file=sp_path, legacy=True, add_bos_token=True, add_eos_token=False)
    tok.save_pretrained(args.out)
    print("valutazione finale:", evaluate(model, sp, eval_rows, device, 400), flush=True)
    print(f"Modello salvato in {args.out}. Converti con convert_hf_to_gguf.py.")


if __name__ == "__main__":
    main()
