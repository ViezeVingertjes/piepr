/* `text` with every {name} that has a value replaced by it. */
function fill(text, values) {
  return text.replace(/\{(\w+)\}/g, function (place, name) { return name in values ? values[name] : place; });
}
