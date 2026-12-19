#!/usr/bin/env python3
"""Generate a Fortran 2003 MPIW ABI 3 provider for the Open MPI 5 C ABI."""

import argparse
import json
import re
from pathlib import Path

HERE = Path(__file__).resolve().parent
MPIW = HERE.parents[1] / "src" / "mpiwrap"

TYPES = {
    "int": ("integer(c_int)", "integer"),
    "MPI_Fint": ("integer(c_int)", "integer"),
    "double": ("real(c_double)", "double"),
    **{
        f"MPI_{name}": ("type(c_ptr)", "pointer")
        for name in ("Comm", "Datatype", "Group", "Op", "Errhandler")
    },
}


def definitions(header, name):
    return [
        value.split("/*", 1)[0].strip()
        for value in re.findall(rf"(?m)^#\s*define\s+{name}\s+([^\n]+)", header)
    ]


def integer_constant(header, name):
    values = definitions(header, name)
    if len(values) == 1:
        value = values[0]
        if re.fullmatch(r"-?\d+", value):
            return int(value)
        if re.fullmatch(r"\w+", value) and value != name:
            return integer_constant(header, value)
    # Open MPI spells the communicator comparison results as a C enum.
    comparison = ("MPI_IDENT", "MPI_CONGRUENT", "MPI_SIMILAR", "MPI_UNEQUAL")
    if name in comparison and re.search(
        r"enum\s*\{\s*" + r"\s*,\s*".join(comparison) + r"\s*\}", header
    ):
        return comparison.index(name)
    raise ValueError(f"cannot read Open MPI integer constant {name}")


def validate_header(header):
    if definitions(header, "OMPI_MAJOR_VERSION") != ["5"]:
        raise ValueError("an Open MPI 5 mpi.h is required")
    if definitions(header, "ompi_fortran_integer_t") != ["int"]:
        raise ValueError("this provider requires Open MPI MPI_Fint to be C int")
    status = re.search(r"struct ompi_status_public_t\s*\{([^}]*)\}", header)
    expected = (
        "int MPI_SOURCE; int MPI_TAG; int MPI_ERROR; int _cancelled; size_t _ucount;"
    )
    if (
        not status
        or " ".join(re.sub(r"/\*.*?\*/", "", status[1], flags=re.DOTALL).split())
        != expected
    ):
        raise ValueError("unrecognized Open MPI MPI_Status layout")
    for handle in ("Comm", "Group", "Datatype", "Request", "Op", "Errhandler"):
        if not re.search(rf"typedef struct \w+ \*MPI_{handle};", header):
            raise ValueError(f"unrecognized Open MPI MPI_{handle} representation")


def function_sources(function, signature):
    name = function["name"]
    return_type = TYPES[function["signature"].partition(f" {name}(")[0]]
    result_declaration, result_kind = return_type
    arguments = [f"a{i}" for i in range(len(function["arguments"]))]
    args = ", ".join(arguments)
    interface = [
        f"    function native_{name}({args}) bind(C, name='{name}') result(rc)",
        "      import c_int, c_ptr, c_double",
    ]
    forward = []
    for index, metadata in enumerate(function["arguments"]):
        argument = arguments[index]
        if metadata["conversion"] in ("scalar_value", "opaque_handle_value"):
            declaration, kind = TYPES[metadata["c_type"]]
            forward.append(f"load_{kind}({argument})")
        else:
            declaration = "type(c_ptr)"
            forward.append(argument)
        interface.append(f"      {declaration}, value :: {argument}")
    interface += [f"      {result_declaration} :: rc", "    end function"]

    transport_args = ", ".join([*arguments, "output"])
    call = ", &\n      ".join(forward)
    continuation = f" &\n      {call}" if call else ""
    wrapper = [
        f"  subroutine wrap_{name}({transport_args}) bind(C)",
        f"    type(c_ptr), value :: {transport_args}",
        f"    call store_{result_kind}(output, native_{name}({continuation}))",
        "  end subroutine",
    ]
    identifier, version, arity = signature
    if len(arguments) != arity:
        raise ValueError(f"{name} does not match the MPIW signature table")
    signed_identifier = identifier if identifier < 2**31 else identifier - 2**32
    return interface, wrapper, signed_identifier, version, arity


def constant_source(header, name, category, index):
    if category == "provider_handle":
        names = definitions(header, name)
        symbol = (
            re.fullmatch(r"OMPI_PREDEFINED_GLOBAL\(\s*\w+,\s*(\w+)\)", names[0])
            if len(names) == 1
            else None
        )
        if not symbol:
            raise ValueError(f"cannot read Open MPI handle symbol for {name}")
        key = symbol[1]
        initialize = [
            f"    handles({index}) = lookup(library, '{key}'//c_null_char)",
            f"    if (.not. c_associated(handles({index}))) then",
            f"      error = 'Open MPI symbol {key} is missing'",
            "      return",
            "    end if",
        ]
        return initialize, "pointer", f"handles({index})"
    if category in ("provider_integer", "compile_time_integer"):
        return [], "integer", f"{integer_constant(header, name)}_c_int"
    if category in ("buffer_sentinel", "status_sentinel", "status_array_sentinel"):
        for expression in definitions(header, name):
            value = re.fullmatch(r"\(\(\w+\s*\*\)\s*(\d+)\)", expression)
            if value:
                literal = value[1]
                pointer = (
                    "c_null_ptr"
                    if literal == "0"
                    else f"transfer({literal}_c_intptr_t, c_null_ptr)"
                )
                return [], "pointer", pointer
    raise ValueError(f"cannot read Open MPI constant {name} ({category})")


def render(header):
    validate_header(header)
    if (
        "PLUMED_MPIW_PROVIDER_ABI_MAJOR UINT32_C(3)"
        not in (MPIW / "provider-abi.h.in").read_text()
    ):
        raise ValueError("the Fortran descriptor mirrors MPIW provider ABI major 3")

    signatures = {
        name: (int(identifier, 16), int(version), int(arity))
        for name, identifier, version, arity in re.findall(
            r"^\s*PLUMED_MPIW_NATIVE_FUNCTION\((MPI_\w+), (0x[0-9a-f]+), (\d+), (\d+)\)",
            (MPIW / "mpiwrap.cpp").read_text(),
            re.MULTILINE,
        )
    }
    functions = [
        item
        for item in json.loads((MPIW / "argument-metadata.json").read_text())[
            "functions"
        ]
        if item.get("native_adapter") == "implemented"
    ]
    constants = [
        item
        for item in json.loads((MPIW / "constant-metadata.json").read_text())[
            "constants"
        ]
        if item.get("native_adapter") == "implemented"
    ]
    interfaces, wrappers, initialize, entries, value_entries = [], [], [], [], []

    for index, function in enumerate(functions, 1):
        name = function["name"]
        interface, wrapper, identifier, version, arity = function_sources(
            function, signatures[name]
        )
        interfaces.extend([*interface, ""])
        wrappers.extend([*wrapper, ""])
        entries += [
            f"    functions({index}) = function_entry(function_size, c_loc(function_names({index})(1:1)), &",
            f"        {identifier}_c_int32_t, {version}_c_int32_t, {arity}_c_int32_t, c_funloc(wrap_{name}))",
        ]

    handle_count = 0
    for index, constant in enumerate(constants, 1):
        name = constant["standard_api_name"]
        category = constant["class"]
        if category == "provider_handle":
            handle_count += 1
        setup, kind, value = constant_source(header, name, category, handle_count)
        initialize.extend(setup)
        wrappers += [
            f"  subroutine value_{name}(output) bind(C)",
            "    type(c_ptr), value :: output",
            f"    call store_{kind}(output, {value})",
            "  end subroutine",
            "",
        ]
        value_entries += [
            f"    accessors({index}) = c_funloc(value_{name})",
            f"    values({index}) = metadata_entry(metadata_size, 7_c_int32_t, 0_c_int32_t, &",
            f"        c_loc(value_names({index})(1:1)), funptr_size, {kind}_size, c_loc(accessors({index})))",
        ]

    def names(values):
        return ", &\n".join(f"      '{value}'//c_null_char" for value in values)

    values = {
        "FUNCTION_COUNT": str(len(functions)),
        "VALUE_COUNT": str(len(constants)),
        "HANDLE_COUNT": str(handle_count),
        "FUNCTION_NAMES": names(item["name"] for item in functions),
        "VALUE_NAMES": names(
            f"value:{item['standard_api_name']}" for item in constants
        ),
        "NATIVE_INTERFACES": "\n".join(interfaces),
        "FIND_HANDLES": "\n".join(initialize),
        "REGISTER_FUNCTIONS": "\n".join(entries),
        "REGISTER_VALUES": "\n".join(value_entries),
        "CALLBACKS": "\n".join(wrappers),
    }
    source = (HERE / "openmpi_provider.f90.in").read_text()
    return re.sub(r"@([A-Z_]+)@", lambda match: values[match[1]], source)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--with-procedural-interface",
        action="store_true",
        help="bundle the typed PLUMED module and optional MPI injection in a .F90 file",
    )
    parser.add_argument(
        "mpi_header", type=Path, help="mpi.h from the selected Open MPI"
    )
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        source = render(args.mpi_header.read_text())
        if args.with_procedural_interface:
            interface = (HERE.parent / "plumed.f90").read_text()
            helpers = (HERE / "plumed_mpiw_legacy.f90").read_text()
            source = (
                f"{interface}\n#if defined(MPI) && defined(PLUMED_MPIW_OPENMPI)\n"
                f"{source}\n{helpers}"
                "#else\n"
                "! CMake scans module declarations in inactive preprocessor branches.\n"
                "module plumed_mpiw_abi\nend module plumed_mpiw_abi\n"
                "module plumed_openmpi_provider\nend module plumed_openmpi_provider\n"
                "module plumed_mpiw_legacy\nend module plumed_mpiw_legacy\n"
                "#endif\n"
            )
        args.output.write_text(source)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")


if __name__ == "__main__":
    main()
