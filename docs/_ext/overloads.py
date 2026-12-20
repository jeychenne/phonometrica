"""Overloaded functions: the script API documents ``len()`` for strings, lists, tables... Sphinx warns about each
description after the first one. Here they are accepted, and a reference such as :func:`len` leads to the description on
the same page if there is one, and to the first one otherwise."""

from sphinx.domains.python import PythonDomain


class OverloadDomain(PythonDomain):

    def note_object(self, name, objtype, node_id, aliased=False, location=None):
        page = self.env.current_document.docname if hasattr(self.env, 'current_document') else self.env.docname
        if name in self.objects and not aliased:
            self.data.setdefault('overloads', {}).setdefault((page, name), node_id)
            return
        super().note_object(name, objtype, node_id, aliased, location)

    def resolve_xref(self, env, fromdocname, builder, typ, target, node, contnode):
        result = super().resolve_xref(env, fromdocname, builder, typ, target, node, contnode)
        here = self.data.get('overloads', {}).get((fromdocname, target))
        if here and result is not None and self.objects[target].docname != fromdocname:
            result.attributes.pop('refuri', None)
            result['refid'] = here
        return result

    def clear_doc(self, docname):
        super().clear_doc(docname)
        overloads = self.data.get('overloads', {})
        for key in [k for k in overloads if k[0] == docname]:
            del overloads[key]

    def merge_domaindata(self, docnames, otherdata):
        super().merge_domaindata(docnames, otherdata)
        self.data.setdefault('overloads', {}).update(otherdata.get('overloads', {}))


def setup(app):
    app.add_domain(OverloadDomain, override=True)
    return {'parallel_read_safe': True, 'parallel_write_safe': True}
