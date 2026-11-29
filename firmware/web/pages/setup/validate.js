/* What is wrong with a network name or a password, as a sentence; "" when
 * nothing is. The limits count bytes, as the device does. */

function bytes(s) { return new TextEncoder().encode(s).length; }

/* Says so when the text has letters that take more than one byte. */
function tooLong(s, max) {
  return fill(bytes(s) === s.length ? "[[Too long: max {max} characters.]]" :
    "[[Too long: max {max} characters (accents and emoji count extra).]]", { max: max });
}

function ssidError(value, max) {
  var n = bytes(value);
  return n === 0 ? "[[Enter a network name.]]" : n > max ? tooLong(value, max) : "";
}

/* `required`: the network is known to have a password. */
function passError(value, min, max, required) {
  var n = bytes(value);
  return n > max ? tooLong(value, max) :
    (n > 0 || required) && n < min ? fill("[[At least {min} characters.]]", { min: min }) : "";
}
