// The language of a caption: the stream carries the text in the language the player's game is set to, but not which one it is. Common short words decide; '' = not sure (no tag is shown then).
const WORDS = {
  en: 'the you your is are and of to my this will not what be it i me we have do for with that no can but in an let time who', es: 'el la los que de y no es mi tu un una por con te me lo se eres para como está más sí',
  fr: 'le la les que de et ne pas est mon ton un une je tu vous nous dans pour ce se moi suis des du qui', de: 'der die das und ist nicht ich du dein mein ein eine wir ihr zu mit den dich mich sie es auf was',
  it: 'il la che di e non è mio tuo un una per con ti mi lo sei sono del della io noi questo come gli',
};
const SETS = Object.entries(WORDS).map(([k, w]) => [k, new Set(w.split(' '))]);
export const LANG_NAME = { en: 'English', es: 'Spanish', fr: 'French', de: 'German', it: 'Italian', ja: 'Japanese' };
export function langOf(text) {
  if (/[\u3040-\u30ff]/.test(text)) return 'ja';
  const words = text.toLowerCase().match(/[\p{L}]+/gu) || [], n = SETS.map(([k, s]) => [k, words.filter((w) => s.has(w)).length]);
  if (/[¿¡ñ]/.test(text)) n.find((x) => x[0] === 'es')[1] += 3; if (/ß/.test(text)) n.find((x) => x[0] === 'de')[1] += 3;
  n.sort((a, b) => b[1] - a[1]); return n[0][1] >= 2 && n[0][1] > n[1][1] ? n[0][0] : '';
}
