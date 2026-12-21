#!/usr/bin/env python3
"""Mette a punto (LoRA) un modello instruct più grande sulle impostazioni di photoHelper.

Da eseguire sul proprio PC con una GPU NVIDIA (bastano 6-8 GB per un modello da 0.5-1.5 miliardi di
parametri). Il modello impara il formato della scena di photoHelper e mantiene il suo template di
chat, quindi nell'app risponde sia alle impostazioni della scena sia alle domande libere.

Uso:
    photoHelper --genera-dataset dataset.jsonl 30000
    python finetune_lora.py dataset.jsonl --base Qwen/Qwen2.5-0.5B-Instruct --out photohelper-qwen
    python <llama.cpp>/convert_hf_to_gguf.py photohelper-qwen --outtype q8_0 \\
        --model-name photohelper-qwen-0.5b --outfile photohelper-qwen-0.5b.gguf

Il nome del modello deve contenere "photohelper": così l'app sa che conosce il formato della scena.
Requisiti: pip install torch transformers peft accelerate
"""
import argparse
import json
import math
import random
import time

import torch
from peft import LoraConfig, get_peft_model
from transformers import AutoModelForCausalLM, AutoTokenizer


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dataset")
    ap.add_argument("--base", default="Qwen/Qwen2.5-0.5B-Instruct")
    ap.add_argument("--out", default="photohelper-qwen")
    ap.add_argument("--epochs", type=float, default=1.0)
    ap.add_argument("--batch", type=int, default=16)
    ap.add_argument("--lr", type=float, default=2e-4)
    ap.add_argument("--rank", type=int, default=16)
    ap.add_argument("--max-len", type=int, default=512)
    ap.add_argument("--limit", type=int, default=0, help="usa solo i primi N esempi")
    args = ap.parse_args()

    random.seed(1)
    torch.manual_seed(1)
    device = "cuda" if torch.cuda.is_available() else "cpu"
    if device == "cpu":
        print("Attenzione: nessuna GPU CUDA, l'addestramento sulla CPU sarà molto lento.")
    tok = AutoTokenizer.from_pretrained(args.base)
    dtype = torch.bfloat16 if device == "cuda" and torch.cuda.is_bf16_supported() else torch.float32
    model = AutoModelForCausalLM.from_pretrained(args.base, torch_dtype=dtype).to(device)
    model.gradient_checkpointing_enable()
    model.enable_input_require_grads()
    model = get_peft_model(model, LoraConfig(
        r=args.rank, lora_alpha=2 * args.rank, lora_dropout=0.05, task_type="CAUSAL_LM",
        target_modules=["q_proj", "k_proj", "v_proj", "o_proj", "gate_proj", "up_proj", "down_proj"]))
    model.print_trainable_parameters()

    rows = [json.loads(l) for l in open(args.dataset, encoding="utf-8") if l.strip()]
    if args.limit:
        rows = rows[:args.limit]
    data = []
    for r in rows:
        # Stesso testo che l'app manda al modello: la scena, poi la risposta e il token di fine.
        p = tok(r["prompt"], add_special_tokens=True)["input_ids"]
        a = tok(r["risposta"], add_special_tokens=False)["input_ids"] + [tok.eos_token_id]
        data.append(((p + a)[:args.max_len], ([-100] * len(p) + a)[:args.max_len]))

    opt = torch.optim.AdamW([p for p in model.parameters() if p.requires_grad], lr=args.lr, weight_decay=0.0)
    steps = int(math.ceil(len(data) / args.batch) * args.epochs)
    sched = torch.optim.lr_scheduler.LambdaLR(opt, lambda s: min(1.0, (s + 1) / 30) * max(0.05, 1 - s / steps))
    pad = tok.pad_token_id if tok.pad_token_id is not None else tok.eos_token_id
    model.train()
    step, t0 = 0, time.time()
    while step < steps:
        random.shuffle(data)
        for i in range(0, len(data), args.batch):
            chunk = data[i:i + args.batch]
            n = max(len(c[0]) for c in chunk)
            ids = torch.full((len(chunk), n), pad, dtype=torch.long)
            lab = torch.full((len(chunk), n), -100, dtype=torch.long)
            att = torch.zeros((len(chunk), n), dtype=torch.long)
            for k, (x, y) in enumerate(chunk):
                ids[k, :len(x)] = torch.tensor(x)
                lab[k, :len(y)] = torch.tensor(y)
                att[k, :len(x)] = 1
            loss = model(input_ids=ids.to(device), attention_mask=att.to(device), labels=lab.to(device)).loss
            loss.backward()
            opt.step()
            sched.step()
            opt.zero_grad(set_to_none=True)
            step += 1
            if step % 20 == 0:
                print(f"passo {step}/{steps}  loss {loss.item():.4f}  {time.time() - t0:.0f} s", flush=True)
            if step >= steps:
                break

    # Unisce i pesi LoRA al modello: il risultato si converte direttamente in GGUF.
    model = model.merge_and_unload()
    model.save_pretrained(args.out, safe_serialization=True)
    tok.save_pretrained(args.out)
    print(f"Modello salvato in {args.out}. Converti con convert_hf_to_gguf.py (vedi l'intestazione).")


if __name__ == "__main__":
    main()
