#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Convert a checkpoint of tools/train_tagger.py into a GGUF file for Phonometrica's part-of-speech tagger
(development tool; Python is not needed at run time).

    python -I tools/convert_tagger.py runs/release/model.pt tagger-fr-camembertv2-v1-f16.gguf --type f16

For a checkpoint written before the lexicon existed, give the splits it was trained on and the scores measured with
the lexicon (tools/tagger_reference.py):

    ... --data ~/Data/tagger-spike/ud --lexicon rhap:train rhap:dev ps:train ps:dev \\
        --fallback gsd:train gsd:dev gsd:test --results REFDIR/scores.json

--type sets the storage type of the large matrices (embeddings and transformer layers): f32 or f16. Biases,
normalisation weights and the three output layers are always stored in f32.

The file is self-describing (read by phon/application/text_encoder.cpp and phon/application/tagger.cpp; keep them in
step):

    general.name, general.license, general.architecture ("tagger")
    encoder.architecture ("roberta" or "bert"), encoder.hidden_size, encoder.num_layers, encoder.num_heads,
    encoder.intermediate_size, encoder.hidden_act, encoder.layer_norm_eps, encoder.max_positions (subwords per
    sequence, [CLS] and [SEP] included), encoder.position_offset (position of the first subword in the position
    embeddings: padding id + 1 for RoBERTa), encoder.vocab
    wordpiece.unk_token, wordpiece.continuation_prefix, wordpiece.max_input_chars_per_word, wordpiece.unk_id,
    wordpiece.cls_id, wordpiece.sep_id, wordpiece.pad_id, wordpiece.normalizer.patterns and .replacements (regular
    expressions replaced in order), wordpiece.pretokenizer.patterns and .behaviors ("isolated" or "removed"), all
    taken from the encoder's tokenizer.json (Oniguruma syntax, translated to PCRE2 where they differ: \\uXXXX)
    tagger.language, tagger.version, tagger.source, tagger.training_data, tagger.accuracy (one line per evaluation
    set)
    tagger.upos, tagger.feats, tagger.lemma_rules: label inventories, in the order of the output layers. A lemma
    rule "<case><k>:<suffix>" lowercases the form (case L) or keeps it (K), removes its k last characters and
    appends the suffix; tagger.lemma_rules.format says so in the file
    tagger.lexicon: the lemma rules of the training forms, "form<TAB>UPOS<TAB>rule<TAB>count[<TAB>rule<TAB>count...]"
    (form in lower case, rules most frequent first): a token whose form and predicted UPOS are listed takes the lemma
    of the most frequent rule, the lemma head's scores breaking ties; tagger.lexicon.format says so in the file.
    Optional: without it, lemmas come from the lemma head
    tagger.lexicon.fallback: the same for a written treebank (UD_French-GSD), looked up for the tokens that
    tagger.lexicon lacks, before the lemma head; tagger.lexicon.fallback.source names its data. Optional
    tagger.window_length, tagger.window_stride, tagger.max_subwords
    tagger.tokenizer.elisions (elided forms split after the apostrophe: "l'"), tagger.tokenizer.enclitics (forms
    split before the hyphen: "-ce"), tagger.tokenizer.exceptions ("word<TAB>token token...", lower case)
    tagger.tokenizer.split_hyphens (1: split the other words after each hyphen, unless they have digits),
    tagger.tokenizer.prefixes (exceptions to the former: "co-"). Optional, for English
Tensors: enc.word_emb, enc.pos_emb, enc.type_emb, enc.emb_norm.{weight,bias}, enc.layers.N.{attn.q, attn.k, attn.v,
attn.o, norm1, ff.in, ff.out, norm2}.{weight,bias}, head.{upos,feats,lemma}.{weight,bias}.
"""

import argparse
import importlib.util
import json
import os
import re
import sys

import numpy as np


def onig_to_pcre2(pattern):
    """The tokenizer.json patterns use Oniguruma syntax; PCRE2 does not know \\uXXXX."""
    return re.sub(r"\\u([0-9A-Fa-f]{4})", r"\\x{\1}", pattern)


# The normaliser and the pre-tokeniser of BERT, as regular expressions. Chinese characters are isolated by the
# pre-tokeniser rather than surrounded with spaces by the normaliser, which comes to the same.
BERT_CLEAN = [(r'(?![\t\n\r])\p{C}|\x{FFFD}', ''), (r'\s', ' ')]
BERT_CHINESE = (r'[\x{4E00}-\x{9FFF}\x{3400}-\x{4DBF}\x{20000}-\x{2A6DF}\x{2A700}-\x{2B73F}\x{2B740}-\x{2B81F}'
                r'\x{2B920}-\x{2CEAF}\x{F900}-\x{FAFF}\x{2F800}-\x{2FA1F}]')
BERT_SPLITS = [(r'\s+', 'removed'), (r'[\x21-\x2F\x3A-\x40\x5B-\x60\x7B-\x7E]|\p{P}', 'isolated')]


def load_trainer():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'train_tagger.py')
    spec = importlib.util.spec_from_file_location('train_tagger', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('checkpoint', help='model.pt written by tools/train_tagger.py')
    ap.add_argument('output', help='GGUF file to write')
    ap.add_argument('--type', default='f16', choices=['f32', 'f16'])
    ap.add_argument('--name', default='tagger-fr-camembertv2-v1')
    ap.add_argument('--version', default='1')
    ap.add_argument('--license', default='cc-by-sa-4.0', help='licence of the model, stored in the file')
    ap.add_argument('--data', default='~/Data/tagger-spike/ud', help='treebanks, for --lexicon')
    ap.add_argument('--lexicon', nargs='+', help='build the lexicon from these splits (the training splits)')
    ap.add_argument('--no-lexicon', action='store_true', help='store no lexicon')
    ap.add_argument('--fallback', nargs='+', help='build the fallback lexicon from these splits (gsd:train...)')
    ap.add_argument('--no-fallback', action='store_true', help='store no fallback lexicon')
    ap.add_argument('--results', help='scores.json of tools/tagger_reference.py, replacing the checkpoint\'s scores')
    args = ap.parse_args()

    import torch
    import gguf
    from transformers import AutoConfig
    from huggingface_hub import hf_hub_download

    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    sd, meta = ck['state_dict'], ck['meta']
    tt = load_trainer()
    lexicon = tt.checkpoint_lexicon(meta, args.data, args.lexicon, args.no_lexicon)
    fallback, fallback_source = tt.checkpoint_fallback(meta, args.data, args.fallback, none=args.no_fallback)
    results = meta['results']
    if args.results:
        results = json.load(open(args.results))
        if set(results) != set(meta['results']):
            sys.exit('--results has the sets %s, the checkpoint %s' % (sorted(results), sorted(meta['results'])))
    cfg = AutoConfig.from_pretrained(meta['encoder'])
    if cfg.model_type not in ('roberta', 'bert', 'camembert'):
        sys.exit('unsupported encoder: %s' % cfg.model_type)
    if cfg.hidden_act != 'gelu':
        sys.exit('only GELU (erf) is supported')
    if getattr(cfg, 'position_embedding_type', 'absolute') != 'absolute':
        sys.exit('only absolute position embeddings are supported')
    roberta = cfg.model_type in ('roberta', 'camembert')
    offset = cfg.pad_token_id + 1 if roberta else 0

    tj = json.load(open(hf_hub_download(meta['encoder'], 'tokenizer.json'), encoding='utf-8'))
    model = tj['model']
    # Older files do not name the type; only WordPiece has a limit of characters per word.
    if model.get('type', 'WordPiece') != 'WordPiece' or 'max_input_chars_per_word' not in model:
        sys.exit('only WordPiece tokenisers are supported')
    vocab = [None] * len(model['vocab'])
    for t, i in model['vocab'].items():
        vocab[i] = t
    if any(t is None for t in vocab) or len(vocab) != cfg.vocab_size:
        sys.exit('the vocabulary does not match the model')

    def seq(node):
        if node is None:
            return []
        if node['type'] == 'Sequence':
            return node.get('normalizers') or node.get('pretokenizers') or []
        return [node]

    norm_patterns, norm_repl = [], []
    split_patterns, split_behaviors = [], []
    for n in seq(tj['normalizer']):
        if n['type'] == 'BertNormalizer':
            if n['lowercase'] or n['strip_accents'] or not n['clean_text']:
                sys.exit('unsupported normaliser: %s' % json.dumps(n)[:200])
            for pattern, replacement in BERT_CLEAN:
                norm_patterns.append(pattern)
                norm_repl.append(replacement)
            if n['handle_chinese_chars']:
                split_patterns.append(BERT_CHINESE)
                split_behaviors.append('isolated')
            continue
        if n['type'] != 'Replace' or 'Regex' not in n['pattern']:
            sys.exit('unsupported normaliser: %s' % json.dumps(n)[:200])
        norm_patterns.append(onig_to_pcre2(n['pattern']['Regex']))
        norm_repl.append(n['content'])
    for p in seq(tj['pre_tokenizer']):
        if p['type'] == 'BertPreTokenizer':
            for pattern, behavior in BERT_SPLITS:
                split_patterns.append(pattern)
                split_behaviors.append(behavior)
            continue
        if p['type'] != 'Split' or 'Regex' not in p['pattern'] or p.get('invert') or \
                p['behavior'] not in ('Isolated', 'Removed'):
            sys.exit('unsupported pre-tokeniser: %s' % json.dumps(p)[:200])
        split_patterns.append(onig_to_pcre2(p['pattern']['Regex']))
        split_behaviors.append(p['behavior'].lower())
    post = tj['post_processor']
    if post['type'] == 'TemplateProcessing':
        cls_id, sep_id = (int(post['special_tokens'][t]['ids'][0]) for t in ('[CLS]', '[SEP]'))
    else:
        cls_id, sep_id = int(post['cls'][1]), int(post['sep'][1])
    unk_id = model['vocab'][model['unk_token']]

    qtype = args.type
    w = gguf.GGUFWriter(args.output, 'tagger')
    w.add_name(args.name)
    w.add_string('general.license', args.license)
    w.add_string('general.source.url', meta['encoder_url'])
    w.add_string('encoder.architecture', 'roberta' if roberta else 'bert')
    w.add_uint32('encoder.hidden_size', cfg.hidden_size)
    w.add_uint32('encoder.num_layers', cfg.num_hidden_layers)
    w.add_uint32('encoder.num_heads', cfg.num_attention_heads)
    w.add_uint32('encoder.intermediate_size', cfg.intermediate_size)
    w.add_string('encoder.hidden_act', cfg.hidden_act)
    w.add_float32('encoder.layer_norm_eps', float(cfg.layer_norm_eps))
    w.add_uint32('encoder.max_positions', cfg.max_position_embeddings - offset)
    w.add_uint32('encoder.position_offset', offset)
    w.add_array('encoder.vocab', vocab)
    w.add_string('wordpiece.unk_token', model['unk_token'])
    w.add_string('wordpiece.continuation_prefix', model['continuing_subword_prefix'])
    w.add_uint32('wordpiece.max_input_chars_per_word', model['max_input_chars_per_word'])
    w.add_uint32('wordpiece.unk_id', unk_id)
    w.add_uint32('wordpiece.cls_id', cls_id)
    w.add_uint32('wordpiece.sep_id', sep_id)
    w.add_uint32('wordpiece.pad_id', cfg.pad_token_id)
    w.add_array('wordpiece.normalizer.patterns', norm_patterns)
    w.add_array('wordpiece.normalizer.replacements', norm_repl)
    w.add_array('wordpiece.pretokenizer.patterns', split_patterns)
    w.add_array('wordpiece.pretokenizer.behaviors', split_behaviors)

    w.add_string('tagger.language', meta['language'])
    w.add_string('tagger.version', args.version)
    w.add_string('tagger.source', '%s (%s)' % (meta['encoder'], meta['encoder_url']))
    w.add_string('tagger.training_data', meta['training_data'] + (
        '; fallback lexicon of lemmas: %s' % fallback_source if fallback is not None else ''))
    w.add_string('tagger.accuracy', '\n'.join(
        # No features in the data of this set: 0.
        '%s: UPOS %.2f, %slemma %.2f' % (k, v['upos'], 'features %.2f, ' % v['feats'] if v['feats'] else '', v['lemma'])
        for k, v in sorted(results.items())))
    w.add_array('tagger.upos', meta['upos'])
    w.add_array('tagger.feats', meta['feats'])
    w.add_array('tagger.lemma_rules', meta['lemma_rules'])
    w.add_string('tagger.lemma_rules.format', '<case><k>:<suffix>: lowercase the form (case L) or keep it (K), '
                 'remove its k last characters (Unicode code points), append the suffix')
    if lexicon is not None:
        w.add_array('tagger.lexicon', lexicon.to_lines())
        w.add_string('tagger.lexicon.format', 'form<TAB>UPOS<TAB>rule<TAB>count[<TAB>rule<TAB>count...], form in lower '
                     'case, rules most frequent first: a token whose form and predicted UPOS are listed takes the '
                     'most frequent rule (ties: the highest score of the lemma output layer) instead of the predicted '
                     'one; tagger.lexicon.fallback, same format, is looked up for the tokens that tagger.lexicon '
                     'lacks')
    if fallback is not None:
        w.add_array('tagger.lexicon.fallback', fallback.to_lines())
        w.add_string('tagger.lexicon.fallback.source', fallback_source)
    w.add_uint32('tagger.window_length', meta['window_length'])
    w.add_uint32('tagger.window_stride', meta['window_stride'])
    w.add_uint32('tagger.max_subwords', meta['max_subwords'])
    rules = meta['tokenizer_rules']
    w.add_array('tagger.tokenizer.elisions', rules['elisions'])
    w.add_array('tagger.tokenizer.enclitics', rules['enclitics'])
    w.add_array('tagger.tokenizer.exceptions', ['%s\t%s' % (k, ' '.join(v)) for k, v in rules['exceptions'].items()])
    if rules.get('split_hyphens'):
        w.add_uint32('tagger.tokenizer.split_hyphens', 1)
        w.add_array('tagger.tokenizer.prefixes', rules['prefixes'])

    n_params = 0

    def add(name, key, big=False):
        nonlocal n_params
        a = sd[key].detach().float().cpu().numpy().astype(np.float32)
        n_params += a.size
        if big and qtype == 'f16' and a.ndim == 2:
            w.add_tensor(name, a.astype(np.float16))
        else:
            w.add_tensor(name, a)

    prefix = 'encoder.'
    emb = prefix + 'embeddings.'
    add('enc.word_emb', emb + 'word_embeddings.weight', big=True)
    add('enc.pos_emb', emb + 'position_embeddings.weight', big=True)
    add('enc.type_emb', emb + 'token_type_embeddings.weight')
    add('enc.emb_norm.weight', emb + 'LayerNorm.weight')
    add('enc.emb_norm.bias', emb + 'LayerNorm.bias')
    for i in range(cfg.num_hidden_layers):
        s = prefix + 'encoder.layer.%d.' % i
        p = 'enc.layers.%d.' % i
        for nm, k in (('q', 'attention.self.query'), ('k', 'attention.self.key'), ('v', 'attention.self.value'),
                      ('o', 'attention.output.dense'), ('ff.in', 'intermediate.dense'), ('ff.out', 'output.dense')):
            nm = nm if nm.startswith('ff') else 'attn.' + nm
            add(p + nm + '.weight', s + k + '.weight', big=True)
            add(p + nm + '.bias', s + k + '.bias')
        for nm, k in (('norm1', 'attention.output.LayerNorm'), ('norm2', 'output.LayerNorm')):
            add(p + nm + '.weight', s + k + '.weight')
            add(p + nm + '.bias', s + k + '.bias')
    for h in ('upos', 'feats', 'lemma'):
        add('head.%s.weight' % h, '%s.weight' % h)
        add('head.%s.bias' % h, '%s.bias' % h)
    expected = {'upos': len(meta['upos']), 'feats': len(meta['feats']), 'lemma': len(meta['lemma_rules'])}
    for h, n in expected.items():
        if sd['%s.weight' % h].shape[0] != n:
            sys.exit('the %s layer does not match its labels' % h)

    w.write_header_to_file()
    w.write_kv_data_to_file()
    w.write_tensors_to_file()
    w.close()
    print('lexicon: %s' % ('none' if lexicon is None else '%d (form, UPOS) pairs' % len(lexicon)))
    print('fallback lexicon: %s' % ('none' if fallback is None else '%d pairs, %s' % (len(fallback), fallback_source)))
    print('wrote %s (%.1fM parameters, large matrices in %s, %d bytes)' % (args.output, n_params / 1e6, args.type,
                                                                          os.path.getsize(args.output)))


if __name__ == '__main__':
    main()
