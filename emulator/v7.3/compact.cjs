// Shorten only local bindings at build time. Keep the global names used
// by HTML attributes, property names, strings and all source files intact.
module.exports = function compactLocals() {
  const alphabet = 'abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ';
  return {
    visitor: {
      Function: {
        exit(path) {
          const scope = path.scope;
          if (scope.path !== path) return;
          const candidates = Object.values(scope.bindings).filter(b => b.identifier.name.length > 1 &&
            b.scope === scope && b.kind !== 'module' && b.kind !== 'local');
          if (!candidates.length) return;
          const used = new Set();
          path.traverse({
            Identifier(p) { if (p.node.name.length === 1) used.add(p.node.name); }
          });
          const names = Array.from(alphabet).filter(c => !used.has(c) && !scope.hasBinding(c) && !scope.hasGlobal(c));
          for (const b of candidates) {
            if (!names.length) break;
            scope.rename(b.identifier.name, names.shift());
          }
        }
      }
    }
  };
};
