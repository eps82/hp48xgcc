#include "clld.hpp"
#include "compat_error.hpp"

#include <iostream>
#include <set>

int resolve_references(std::list<InternalObjectFile> &obs,
                       std::list<CodeImport> &cimports,
                       std::list<InternalObjectFile *> &shlibs) {
    std::set<Str> unrefs;
    int result = 0;
    int32_t aktshlibnum = 1;
    bool newused = true;

    while (newused) {
        newused = false;
        for (auto &aktob : obs) {
            if (!aktob.used) {
                continue;
            }

            while (!aktob.imports.empty()) {
                Import aktimp = std::move(aktob.imports.front());
                aktob.imports.pop_front();

                if (unrefs.find(aktimp.name) != unrefs.end()) {
                    continue;
                }

                InternalObjectFile *found_ob = nullptr;
                Symbol *foundexp = nullptr;

                for (auto &searchob : obs) {
                    auto it = searchob.exports.find(aktimp.name);
                    if (it != searchob.exports.end()) {
                        found_ob = &searchob;
                        foundexp = &it->second;
                        break;
                    }
                }

                if (found_ob && foundexp) {
                    if (foundexp->isfloat) {
                        std::cerr << "sorry, external floating point symbols not supported, yet.\n";
                        found_ob = nullptr;
                    } else {
                        if (!found_ob->used) {
                            if (found_ob->shared) {
                                found_ob->ShLibNumber = aktshlibnum++;
                                if (aktshlibnum >= 45) {
                                    std::cerr << "ERROR: maximum number of shared libraries exceeded -\n"
                                                 "       use '-static' on one or more of your libraries\n";
                                    found_ob = nullptr;
                                } else {
                                    shlibs.push_back(found_ob);
                                }
                            }
                            if (found_ob) {
                                found_ob->used = true;
                                newused = true;
                            }
                        }
                    }
                }

                if (found_ob && foundexp) {
                    if (aktob.shared) {
                        if (foundexp->numerical) {
                            std::cerr << "ERROR: shared-library imports must be resolved by non-numerical\n"
                                         "       symbols. Violated by symbol '" << aktimp.name << "',\n"
                                         "       imported by shared-library '" << aktob.name << "',\n"
                                         "       exported by object '" << found_ob->name << "'.\n";
                            continue;
                        }

                        aktob.shimports.emplace_back(
                            static_cast<uint32_t>(foundexp->ivalue),
                            found_ob->ShLibNumber,
                            aktimp.name,
                            false);
                        Import *lii = &aktob.shimports.back();

                        if (found_ob->ShLibNumber == 0) {
                            found_ob->intrelocs.emplace_back(&aktob, lii);
                        }
                    } else if (found_ob->shared && !foundexp->numerical) {
                        cimports.emplace_back(
                            aktimp.offset,
                            found_ob->ShLibNumber,
                            aktimp.name,
                            static_cast<uint32_t>(foundexp->ivalue));
                        CodeImport *lic = &cimports.back();

                        aktob.intrelocs.emplace_back(found_ob, static_cast<Import *>(lic));
                    } else {
                        NibStr value(foundexp->ivalue, aktimp.nibsize);
                        if (!foundexp->numerical) {
                            if (aktimp.nibsize < 5) {
                                set_error("label operand too big for import ",
                                          "(" + NtoStr(static_cast<uint64_t>(aktimp.nibsize)) + " < 5)");
                                value.fail = true;
                            } else {
                                found_ob->intrelocs.emplace_back(&aktob, aktimp.offset);
                            }

                            if (aktimp.reloc_demand) {
                                aktob.relocs.emplace_back(aktimp.offset);
                            }
                        }
                        if (value.fail) {
                            add_error("WARNING: symbol '" + aktimp.name + "', imported by\n"
                                      "         object-file '" + aktob.name + "', exported by\n"
                                      "         object-file '" + found_ob->name + "' with invalid value", "");
                            std::cerr << get_error();
                        } else {
                            uint64_t tmp = aktob.body.peek(aktimp.offset, aktimp.nibsize);
                            tmp += foundexp->ivalue;
                            aktob.body.poke(aktimp.offset, tmp, aktimp.nibsize);
                        }
                    }
                } else {
                    if (!shared) {
                        unrefs.insert(aktimp.name);
                        std::cerr << "ERROR: unable to resolve symbol '" << aktimp.name << "',\n"
                                     "       referenced by object-file '" << aktob.name << "'\n";
                        if (unrefs.size() > 50) {
                            std::cerr << "ABORT, too many unresolved symbols\n";
                            return -1;
                        }
                        result = -1;
                    } else {
                        if (aktimp.nibsize < 5 || !aktimp.reloc_demand) {
                            std::cerr << "ERROR: run-time imports for shared libraries must be\n"
                                         "       non-numerical and >= 5 nibbles in size. This is\n"
                                         "       not the case with symbol '" << aktimp.name << "'\n"
                                         "       referenced by object-file '" << aktob.name << "'\n";
                            result = -1;
                        } else {
                            aktob.shimports.emplace_back(aktimp.offset, 5, aktimp.name, true);
                        }
                    }
                }
            }
        }
    }

    return result;
}
