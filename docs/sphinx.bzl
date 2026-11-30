"""sphinx_html: HTML pages made by Sphinx."""

def _sphinx_html_impl(ctx):
    out = ctx.actions.declare_directory(ctx.label.name)

    arguments = ctx.actions.args()
    arguments.add("--source", ctx.attr.source)
    arguments.add("--out", out.path)
    arguments.add_all(ctx.files.srcs)

    ctx.actions.run(
        executable = ctx.executable.builder,
        arguments = [arguments],
        inputs = ctx.files.srcs,
        outputs = [out],
        mnemonic = "Sphinx",
        progress_message = "Building %{label} with Sphinx",
    )

    return [DefaultInfo(files = depset([out]))]

sphinx_html = rule(
    implementation = _sphinx_html_impl,
    attrs = {
        "builder": attr.label(
            mandatory = True,
            executable = True,
            # Not "exec", which .bazelrc's C++ flags don't reach: the pages
            # are built where Nsound is, its usual build serves.
            cfg = "target",
            doc = "build_user_guide.py, with what the pages' code imports.",
        ),
        "source": attr.string(
            mandatory = True,
            doc = "The folder of conf.py, from the workspace's root.",
        ),
        "srcs": attr.label_list(
            allow_files = True,
            doc = "The pages and every file they read.",
        ),
    },
)
