// The catalog.
//
// A hand-written list rather than a database, deliberately: there are ten
// games and a JSON fetch would be a second network round trip before the
// gallery can draw anything. When this grows past a screenful, or when the
// carts move to their own host and want independent release, THEN it earns
// a fetched catalog.
//
// PATHS ARE VERSION-STAMPED even though everything is 1.0.0 today, because
// the shape is what makes the cart URLs cacheable forever:
//
//   /carts/pinochle/1.0.0/pinochle.wasc
//
// A version-stamped URL's bytes can never change, so it is served
// `immutable` (see netlify.toml) and a browser that has it never asks
// again. That matters most for the biggest carts. Overwriting a cart in
// place would force short cache lifetimes on exactly the files where
// caching pays best.
//
// CART_BASE is the ONE line that changes when the carts move to their own
// origin. Everything else -- paths, caching, the player -- stays as is.
export const CART_BASE = '/carts';

// `blurb` is one line for the gallery card. `note` is the thing worth
// knowing before you play, and appears on the player page.
export const GAMES = [
  {
    id: 'jacksorbetter',
    title: 'Jacks or Better',
    version: '1.0.0',
    blurb: 'Classic video poker. Hold, draw, win on a pair of jacks or better.',
    note: 'The cards that made the hand are ringed, so the game teaches the rankings as you play.',
  },
  {
    id: 'fivecardstud',
    title: 'Five Card Stud',
    version: '1.0.0',
    blurb: 'Heads-up stud against the dealer. One hole card, bet street by street.',
    note: 'Flat bet, no bet sizing, and the stack refills on the house if it runs short.',
  },
  {
    id: 'sevencardstud',
    title: 'Seven Card Stud',
    version: '1.0.0',
    blurb: 'Two down, four up, one more down, best five of seven.',
    note: 'The full game. Your best five cards are picked and ringed for you.',
  },
  {
    id: 'spades',
    title: 'Spades',
    version: '1.0.0',
    blurb: 'Partnership Spades: you and a CPU partner against two CPUs.',
    note: 'Books, bags and nil, first team to 500. Cards you cannot legally play are dimmed.',
  },
  {
    id: 'pinochle',
    title: 'Pinochle',
    version: '1.0.0',
    blurb: 'Four-handed partnership pinochle: bid, name trump, pass, meld, twelve tricks.',
    note: 'The ten ranks SECOND, between the ace and the king. Every meld is named and priced for you.',
  },
  {
    id: 'eightball',
    title: 'Eight Ball',
    version: '1.0.0',
    blurb: '3D top-down 8-ball against the house. Aim, draw the cue back, let it go.',
    note: 'Real rigid-body physics, so a struck ball rolls rather than slides.',
  },
  {
    id: 'combo',
    title: 'Combo',
    version: '1.0.0',
    blurb: 'Shoot marbles across a field; two of the same colour merge into the next colour up.',
    note: 'No timer. The life bar is how crowded the table is, so clearing clutter and scoring are the same move.',
  },
  {
    id: 'jewels',
    title: 'Jewels',
    version: '1.0.0',
    blurb: 'Match three. Swap two neighbouring jewels to line up three of a kind.',
    note: 'No clock at all. The board does not move unless you move it, and the hint is free and unlimited.',
  },
  {
    id: 'minigolf',
    title: 'Minigolf',
    version: '1.0.0',
    blurb: 'Twenty-two holes. Drag back from the ball to aim and load, let go to hit.',
    note: 'No stroke limit and no losing score. Par is shown because it is interesting, never as a threshold.',
  },
  {
    id: 'bowling',
    title: 'Bowling',
    version: '1.0.0',
    blurb: 'Ten frames of real ten-pin, scored properly.',
    note: 'The pins knock each other down, which is the whole game. Tap the meter without watching and you get a straight ball.',
  },
];

export const GAMES_BY_ID = new Map(GAMES.map((g) => [g.id, g]));

/** The cart URL for a game. The one place that path shape is decided. */
export function cartURL(game) {
  return `${CART_BASE}/${game.id}/${game.version}/${game.id}.wasc`;
}
