// Submits every <form onsubmit=...> in a page the way a browser runs an inline handler: the form is on the
// handler's scope chain (HTML "getting the current value of the event handler"), and a form exposes each of its
// controls by id and name, so a button id=go makes `go` the button inside the handler, not the page's go().
import vm from 'node:vm';

// html: the page; ctx: the vm context its script ran in. Returns [{handler, result}] per form.
export function submitForms(html, ctx) {
  const out = [];
  for (const [, attrs, body] of html.matchAll(/<form\b([^>]*)>([\s\S]*?)<\/form>/g)) {
    const handler = attrs.match(/onsubmit="([^"]*)"/)?.[1];
    if (handler == null) continue;
    const form = { action: attrs.match(/action=(\S+?)[\s>]/)?.[1] ?? '' };
    for (const [, n] of body.matchAll(/\b(?:id|name)=['"]?([\w-]+)/g)) form[n] = ctx.document.getElementById(n);
    const fn = vm.runInContext('(function(form){with(form){return function(event){' + handler + '\n}}})', ctx)(form);
    out.push({ handler, result: fn.call(form, { preventDefault() {} }) });
  }
  return out;
}
