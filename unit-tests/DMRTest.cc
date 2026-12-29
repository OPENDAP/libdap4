// -*- mode: c++; c-basic-offset:4 -*-

// This file is part of libdap, A C++ implementation of the OPeNDAP Data
// Access Protocol.

// Copyright (c) 2014 OPeNDAP, Inc.
// Author: James Gallagher <jgallagher@opendap.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Lesser General Public
// License as published by the Free Software Foundation; either
// version 2.1 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Lesser General Public License for more details.
//
// You should have received a copy of the GNU Lesser General Public
// License along with this library; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
//
// You can contact OPeNDAP, Inc. at PO Box 112, Saunderstown, RI. 02874-0112.

#include "config.h"

#include <chrono>
#include <cppunit/TestAssert.h>
#include <cppunit/TextTestRunner.h>
#include <cppunit/extensions/HelperMacros.h>
#include <cppunit/extensions/TestFactoryRegistry.h>

#include <memory>
#include <sstream>
#include <string>
#include <thread>

#include "Array.h"
#include "Byte.h"
#include "D4Dimensions.h"
#include "D4Group.h"
#include "D4Opaque.h"
#include "D4StreamMarshaller.h"
#include "Float32.h"
#include "Float64.h"
#include "Grid.h"
#include "Int16.h"
#include "Int32.h"
#include "Sequence.h"
#include "Str.h"
#include "Structure.h"
#include "UInt16.h"
#include "UInt32.h"
#include "Url.h"

#include "D4BaseTypeFactory.h"
#include "D4ParserSax2.h"
#include "DDS.h"
#include "DMR.h"
#include "XMLWriter.h"

#include "GNURegex.h"

#include "util.h"

// To use DBG, go to run_tests_cppunit.h and manually change debug to true
#include "run_tests_cppunit.h"
#include "testFile.h"
#include "test_config.h"

using namespace CppUnit;
using namespace std;
using namespace libdap;

// A root group whose copy always fails; used to check that a failed DMR copy
// leaves the target DMR unchanged and leaks nothing.
class ThrowingGroup : public D4Group {
public:
    explicit ThrowingGroup(const string &name) : D4Group(name) {}
    BaseType *ptr_duplicate() override { throw InternalErr(__FILE__, __LINE__, "ThrowingGroup copy"); }
};

// A factory whose groups are ThrowingGroups, so DMR::root() makes one.
class ThrowingGroupFactory : public D4BaseTypeFactory {
public:
    BaseType *NewVariable(Type t, const string &name) const override {
        if (t == dods_group_c)
            return new ThrowingGroup(name);
        return D4BaseTypeFactory::NewVariable(t, name);
    }
};

class DMRTest : public TestFixture {
private:
public:
    DMRTest() = default;
    ~DMRTest() = default;

    // void setUp()
    // void tearDown()

    bool re_match(Regex &r, const string &s) {
        int match = r.match(s.c_str(), s.length());
        DBG(cerr << "Match: " << match << " should be: " << s.length() << endl);
        return match == static_cast<int>(s.length());
    }

    /**
     * Given the name of a DDS and optional DAS file, build a DMR using the
     * hackery known as transform_to_dap4 and the new DMR ctor.
     *
     * @param dds_file
     * @param attr
     * @return A pointer to the new DMR; caller must delete
     */
    DMR *build_dmr(const string &dds_file, const string &das_file = "") {
        DBG(cerr << __func__ << "() - BEGIN" << endl);
        DBG(cerr << __func__ << "() - dds_file: " << dds_file << endl);
        DBG(cerr << __func__ << "() - das_file: " << das_file << endl);

        try {
            string prefix = string(TEST_SRC_DIR) + "/dmr-testsuite/";

            BaseTypeFactory factory;
            DDS dds(&factory, dds_file);
            dds.parse(prefix + dds_file);
            DBG(cerr << "SOURCE DDS: " << endl);
            DBG(dds.print(cerr));

            if (!das_file.empty()) {
                DAS das;
                das.parse(prefix + das_file);
                dds.transfer_attributes(&das);
                DBG(cerr << "SOURCE DAS: " << endl);
                DBG(das.print(cerr));

                DBG(cerr << "dds.print_das(): " << endl);
                DBG(dds.print_das(cerr));
            }

            D4BaseTypeFactory d4_factory;
            DBG(cerr << __func__ << "() - END" << endl);
            return new DMR(&d4_factory, dds);
        } catch (Error &e) {
            CPPUNIT_FAIL(string("Caught Error: ") + e.get_error_message());
        }

        return 0;
    }

    void test_template(const string &dds_file, const string &dmr_baseline, const string &attr = "") {
        DBG(cerr << __func__ << "() - BEGIN" << endl);
        DMR *dmr = 0;
        try {
            dmr = build_dmr(dds_file, attr);
            XMLWriter xml;
            dmr->print_dap4(xml);
            DBG(cerr << "DMR: " << endl << xml.get_doc() << endl);

            string prefix = string(TEST_SRC_DIR) + "/dmr-testsuite/";
            CPPUNIT_ASSERT(string(xml.get_doc()) == read_test_baseline(prefix + dmr_baseline));
            delete dmr;
        } catch (Error &e) {
            delete dmr;
            CPPUNIT_FAIL(string("Caught Error: ") + e.get_error_message());
        }
        DBG(cerr << __func__ << "() - END" << endl);
    }

    CPPUNIT_TEST_SUITE(DMRTest);

    CPPUNIT_TEST(test_dmr_from_dds_1);
    CPPUNIT_TEST(test_dmr_from_dds_2);
    CPPUNIT_TEST(test_dmr_from_dds_3);
    CPPUNIT_TEST(test_dmr_from_dds_4);
    CPPUNIT_TEST(test_dmr_from_dds_5);
    CPPUNIT_TEST(test_dmr_from_dds_6);

    CPPUNIT_TEST(test_dmr_from_dds_with_attr_1);
    CPPUNIT_TEST(test_dmr_from_dds_with_attr_2);

    CPPUNIT_TEST(test_copy_ctor);
    CPPUNIT_TEST(test_copy_ctor_2);
    CPPUNIT_TEST(test_copy_ctor_3);
    CPPUNIT_TEST(test_copy_ctor_4);
    CPPUNIT_TEST(test_copy_ctor_group_d4dim);
    CPPUNIT_TEST(test_copy_ctor_group_d4dim_complex);
    CPPUNIT_TEST(test_copy_ctor_group_d4dim_complex_2);
    CPPUNIT_TEST(test_copy_ctor_group_d4dim_complex_3);
    CPPUNIT_TEST(test_copy_ctor_flags);
    CPPUNIT_TEST(test_assignment_flags);
    CPPUNIT_TEST(test_assignment_replaces_root);
    CPPUNIT_TEST(test_assignment_failed_copy);
    CPPUNIT_TEST(test_copy_ctor_no_root);
    CPPUNIT_TEST(test_assignment_no_root);

    CPPUNIT_TEST(test_multithread_integrity);

    CPPUNIT_TEST_SUITE_END();

    // Test a DDS with simple scalar types and no attributes
    void test_dmr_from_dds_1() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("test.1", "test.1.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    // What about arrays? This should build shared dimensions
    void test_dmr_from_dds_2() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("fnoc1.nc.dds", "fnoc1.nc.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_3() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("3B42.980909.5.HDF.dds", "3B42.980909.5.HDF.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_4() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("S2000415.HDF.dds", "S2000415.HDF.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_5() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("coads_climatology.nc.dds", "coads_climatology.nc.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_6() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("structure_1.dds", "structure_1.dds.dmr");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_with_attr_1() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("test.1", "test.1.attr.dmr", "test.1.das");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_dmr_from_dds_with_attr_2() {
        // The 'hacked' file has global attributes
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        test_template("3B42.980909.5.HDF.dds", "3B42.980909.5.hacked.2.HDF.attr.dmr", "3B42.980909.5.hacked.2.HDF.das");
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_copy_ctor() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        DMR *dmr = build_dmr("test.1", "test.1.das");
        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        // delete dmr;
        delete dmr_2;
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DBG(cerr << __func__ << "() - END" << endl);
    }

    // m_duplicate() must copy the direct-IO and UTF-8 encoding flags.
    void test_copy_ctor_flags() {
        unique_ptr<DMR> dmr(build_dmr("test.1", "test.1.das"));
        dmr->set_global_dio_flag(true);
        dmr->set_utf8_xml_encoding(true);

        DMR dmr_2(*dmr);
        CPPUNIT_ASSERT(dmr_2.get_global_dio_flag());
        CPPUNIT_ASSERT(dmr_2.get_utf8_xml_encoding());
    }

    void test_assignment_flags() {
        unique_ptr<DMR> dmr(build_dmr("test.1", "test.1.das"));
        dmr->set_global_dio_flag(true);
        dmr->set_utf8_xml_encoding(true);

        D4BaseTypeFactory factory;
        DMR dmr_2(&factory, "dest");
        CPPUNIT_ASSERT(!dmr_2.get_global_dio_flag());
        CPPUNIT_ASSERT(!dmr_2.get_utf8_xml_encoding());
        dmr_2 = *dmr;
        CPPUNIT_ASSERT(dmr_2.get_global_dio_flag());
        CPPUNIT_ASSERT(dmr_2.get_utf8_xml_encoding());
    }

    // Assigning onto a DMR that already has a root group must replace (and free)
    // that group.
    void test_assignment_replaces_root() {
        DMR *src = build_dmr("test.1", "test.1.das");
        DMR *dest = build_dmr("fnoc1.nc.dds", "fnoc1.nc.das");
        const D4Group *dest_old_root = dest->root();
        CPPUNIT_ASSERT(dest_old_root != nullptr);

        *dest = *src;
        CPPUNIT_ASSERT(dest->root() != src->root());

        XMLWriter xml;
        src->print_dap4(xml);
        auto dmr_src = string(xml.get_doc());
        delete src;

        XMLWriter xml2;
        dest->print_dap4(xml2);
        auto dmr_dest = string(xml2.get_doc());
        delete dest;

        CPPUNIT_ASSERT(dmr_src == dmr_dest);
    }

    // If copying the root group throws, the target must keep its own root and
    // name, and nothing may leak (run under valgrind or ASan to check).
    void test_assignment_failed_copy() {
        ThrowingGroupFactory factory;
        DMR src(&factory, "src");
        src.root(); // makes a ThrowingGroup root

        unique_ptr<DMR> dest(build_dmr("test.1", "test.1.das"));
        D4Group *dest_root = dest->root();
        string dest_name = dest->name();

        CPPUNIT_ASSERT_THROW(*dest = src, InternalErr);
        CPPUNIT_ASSERT(dest->root() == dest_root);
        CPPUNIT_ASSERT(dest->name() == dest_name);
    }

    // A DMR builds its root group lazily, so copying one whose root() has never
    // been called must not dereference a null d_root.
    void test_copy_ctor_no_root() {
        D4BaseTypeFactory factory;
        DMR src(&factory, "no_root");

        DMR dmr_copy(src);
        CPPUNIT_ASSERT(dmr_copy.name() == "no_root");
        // The dmr_copy builds its own root on demand, using the copied factory.
        CPPUNIT_ASSERT(dmr_copy.root() != nullptr);
        CPPUNIT_ASSERT(dmr_copy.root()->var_end() == dmr_copy.root()->var_begin());
    }

    void test_assignment_no_root() {
        D4BaseTypeFactory factory;
        DMR src(&factory, "no_root");

        // The target has no root either; assigning onto a DMR that already has one
        // is covered by test_assignment_replaces_root.
        DMR dest(&factory, "dest");

        dest = src;
        CPPUNIT_ASSERT(dest.name() == "no_root");
        CPPUNIT_ASSERT(dest.root() != nullptr);
        CPPUNIT_ASSERT(dest.root()->var_end() == dest.root()->var_begin());
    }

    // This tests if using the copy still works after the original is deleted
    void test_copy_ctor_2() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        DMR *dmr = build_dmr("test.1", "test.1.das");
        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        delete dmr_2;
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DBG(cerr << __func__ << "() - END" << endl);
    }

    // Test the grid/coverage and copy ctor code
    void test_copy_ctor_3() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        DMR *dmr = build_dmr("coads_climatology.nc.dds", "coads_climatology.nc.das");
        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        delete dmr_2;
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DBG(cerr << __func__ << "() - END" << endl);
    }

    // Make the same test as above, but bypass the DMR ctor that uses a DDS object.
    void test_copy_ctor_4() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        D4BaseTypeFactory factory;
        DMR *dmr = new DMR(&factory, "coads");

        string prefix = string(TEST_SRC_DIR) + "/D4-xml/coads_climatology.nc.xml";
        ifstream ifs(prefix.c_str());
        D4ParserSax2 parser;
        parser.intern(ifs, dmr);

        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DMR *dmr_3 = new DMR();
        *dmr_3 = *dmr_2;
        delete dmr_2;

        XMLWriter xml3;
        dmr_3->print_dap4(xml3);
        dmr_dest = string(xml3.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        delete dmr_3;
        DBG(cerr << __func__ << "() - END" << endl);
    }

    // Test when the DAP4 dimension is not under the same group as the variable.
    // The DAP4 dimension "dim" is under the root; the variable "var" is under the group /g.
    void test_copy_ctor_group_d4dim() {

        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);

        D4BaseTypeFactory d4_factory;
        DMR *dmr = new DMR(&d4_factory, "test_grp_d4_dim");
        D4Group *root_grp = dmr->root();
        D4Dimensions *root_dims = root_grp->dims();
        auto d4_dim_unique = make_unique<D4Dimension>("dim", 2);
        root_dims->add_dim_nocopy(d4_dim_unique.release());
        auto g_ptr = make_unique<D4Group>("g");
        auto grp = g_ptr.get();
        auto d_int32 = new Int32("var");
        auto var = new Array("var", d_int32);
        auto var_d4_dim = root_dims->find_dim("dim");
        var->append_dim(var_d4_dim);
        grp->add_var_nocopy(var);
        root_grp->add_group_nocopy(g_ptr.release());
        delete d_int32;

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());

        DBG(cerr << "dmr_src: " << endl << dmr_src << endl);

        DMR *dmr_2 = new DMR(*dmr);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        delete dmr_2;

        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DBG(cerr << __func__ << "() - END" << endl);
    }

    // The simple group test that has one child group and a few variables under the root and the child group.
    void test_copy_ctor_group_d4dim_complex() {

        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        D4BaseTypeFactory factory;
        DMR *dmr = new DMR(&factory, "simple_group");

        string prefix = string(TEST_SRC_DIR) + "/D4-xml/DMR_SimpleGroup.nc4.h5.xml";
        ifstream ifs(prefix.c_str());
        D4ParserSax2 parser;
        parser.intern(ifs, dmr);

        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DMR *dmr_3 = new DMR();
        *dmr_3 = *dmr_2;
        delete dmr_2;

        XMLWriter xml3;
        dmr_3->print_dap4(xml3);
        dmr_dest = string(xml3.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        delete dmr_3;
        DBG(cerr << __func__ << "() - END" << endl);
    }

    // We have two groups under the root group.
    // Each group has variables that share the dimensions of the root and the current group.
    void test_copy_ctor_group_d4dim_complex_2() {

        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        D4BaseTypeFactory factory;
        DMR *dmr = new DMR(&factory, "two_groups");

        string prefix = string(TEST_SRC_DIR) + "/D4-xml/DMR_nc4_2_groups.nc.xml";
        ifstream ifs(prefix.c_str());
        D4ParserSax2 parser;
        parser.intern(ifs, dmr);

        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DMR *dmr_3 = new DMR();
        *dmr_3 = *dmr_2;
        delete dmr_2;

        XMLWriter xml3;
        dmr_3->print_dap4(xml3);
        dmr_dest = string(xml3.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        delete dmr_3;
        DBG(cerr << __func__ << "() - END" << endl);
    }
    // We have two groups under the root group. Under each group, there is another group.
    // Each group has variables that share the dimensions of the root and/or the parent group or the current group.
    // The dimensions of the variables are across there own group and their ancestors.
    // root->g1->g11, root->g2->g21.
    void test_copy_ctor_group_d4dim_complex_3() {

        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);
        D4BaseTypeFactory factory;
        DMR *dmr = new DMR(&factory, "two_groups");

        string prefix = string(TEST_SRC_DIR) + "/D4-xml/DMR_nc4_4_groups.nc.xml";
        ifstream ifs(prefix.c_str());
        D4ParserSax2 parser;
        parser.intern(ifs, dmr);

        DMR *dmr_2 = new DMR(*dmr);

        XMLWriter xml;
        dmr->print_dap4(xml);
        string dmr_src = string(xml.get_doc());
        DBG(cerr << "DMR SRC: " << endl << dmr_src << endl);

        delete dmr;

        XMLWriter xml2;
        dmr_2->print_dap4(xml2);
        string dmr_dest = string(xml2.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);
        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        DMR *dmr_3 = new DMR();
        *dmr_3 = *dmr_2;
        delete dmr_2;

        XMLWriter xml3;
        dmr_3->print_dap4(xml3);
        dmr_dest = string(xml3.get_doc());
        DBG(cerr << "DMR DEST: " << endl << dmr_dest << endl);

        CPPUNIT_ASSERT(dmr_src == dmr_dest);

        delete dmr_3;
        DBG(cerr << __func__ << "() - END" << endl);
    }

    void test_multithread_integrity() {
        DBG(cerr << endl << __func__ << "() - BEGIN" << endl);

        // We build a special DMR+group that has our slow value.
        D4BaseTypeFactory factory;
        DMR dmr(&factory);
        std::unique_ptr<D4Opaque> v(new D4Opaque("slow"));
        v->set_value(D4Opaque::dods_opaque(1024 * 1024 * 5, 0x81u));
        v->set_send_p(true);
        dmr.root()->add_var_nocopy(v.release());
        size_t expected_end_pos = 0;
        // Do a serialize that forces a sync write to compute the expected size.
        {
            std::ostringstream out;
            D4StreamMarshaller m(out, true, false);
            dmr.use_checksums(false);
            dmr.root()->serialize(m, dmr);
            m.put_byte(1);
            expected_end_pos = out.tellp();
        }
        // Do the serialize that causes the overlapped tail async write.
        {
            std::ostringstream out;
            D4StreamMarshaller m(out, true, false);
            dmr.use_checksums(false);
            dmr.root()->serialize(m, dmr);
            size_t out_pos_after = size_t(out.tellp()) + sizeof(dods_int8);
            CPPUNIT_ASSERT(out_pos_after == expected_end_pos);
        }

        DBG(cerr << __func__ << "() - END" << endl);
    }
};

CPPUNIT_TEST_SUITE_REGISTRATION(DMRTest);

int main(int argc, char *argv[]) { return run_tests<DMRTest>(argc, argv) ? 0 : 1; }
