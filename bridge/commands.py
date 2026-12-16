"""Match command phrases and keep the text supplied after a trigger."""
import re

WORD = re.compile(r"[\w]+(?:[-’'][\w]+)*", re.UNICODE)


def words(text):
    return [word.group().casefold().replace("ё", "е") for word in WORD.finditer(text)]


def after_wake(text, name):
    spans = list(WORD.finditer(text))
    wake = words(name)
    if not wake or words(text)[:len(wake)] != wake:
        return None
    return text[spans[len(wake) - 1].end():].lstrip(" ,.!?:;—-")


def literal_match(text, actions):
    spans = list(WORD.finditer(text))
    tokens = words(text)
    prefixes = []
    incomplete = False
    for index, action in enumerate(actions):
        for phrase in action["phrases"]:
            trigger = words(phrase)
            if tokens[:len(trigger)] != trigger:
                continue
            if action.get("mode") != "append":
                if tokens == trigger:
                    return index, ""
            elif len(tokens) > len(trigger):
                tail = text[spans[len(trigger) - 1].end():].lstrip(" ,.!?:;—-")
                prefixes.append((len(trigger), index, tail))
            else:
                incomplete = True
    if incomplete:
        return None, ""
    if prefixes:
        best = max(prefixes)
        if sum(item[0] == best[0] and item[1] != best[1] for item in prefixes) == 0:
            return best[1], best[2]
    return None, ""


def command_match(text, actions, semantic_match):
    index, argument = literal_match(text, actions)
    if index is not None:
        return index, 100.0, argument
    if any(words(phrase) == words(text) for action in actions if action.get("mode") == "append"
           for phrase in action["phrases"]):
        return None, 100.0, ""
    spans = list(WORD.finditer(text))
    candidates = []
    fixed = [(i, action) for i, action in enumerate(actions)
             if action.get("mode") != "append" and action.get("match", "similarity") == "similarity"]
    if fixed:
        index, score = semantic_match(text, [action for _, action in fixed])
        if index is not None:
            candidates.append((score, fixed[index][0], ""))
    by_length = {}
    for index, action in enumerate(actions):
        if action.get("mode") == "append" and action.get("match") == "similarity":
            for phrase in action["phrases"]:
                count = len(words(phrase))
                if 0 < count < len(spans):
                    group = by_length.setdefault(count, {})
                    group.setdefault(index, []).append(phrase)
    for count, group in by_length.items():
        indexes = list(group)
        boundary = spans[count - 1].end()
        index, score = semantic_match(text[:boundary], [{"phrases": group[i]} for i in indexes])
        if index is not None:
            candidates.append((score, indexes[index], text[boundary:].lstrip(" ,.!?:;—-")))
    if not candidates:
        return None, 0.0, ""
    candidates.sort(reverse=True)
    best = candidates[0]
    if any(candidate[1] != best[1] and best[0] - candidate[0] < 2 for candidate in candidates[1:]):
        return None, best[0], ""
    return best[1], best[0], best[2]
